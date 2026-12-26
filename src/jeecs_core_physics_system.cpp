#define JE_IMPL
#include "jeecs/basic.hpp"
#include "jeecs/components.hpp"
#include "jeecs/ecs.hpp"
#include "jeecs/file.hpp"
#include "jeecs/game.hpp"
#include "jeecs/logging.hpp"
#include "jeecs/math.hpp"
#include "jeecs/prefix.hpp"
#include "jeecs/typing.hpp"
#include "jeecs_core_physics_system.hpp"

#include "wo.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cstdint>
#include <cstring>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

namespace physics {};

using namespace std;
using namespace jeecs;
using namespace jeecs::physics;

namespace jeecs::physics::physics2d_detail
{
    namespace
    {
        // ============================================================
        // Strongly-typed Box2D id wrappers (replace former reinterpret macros).
        //
        // Box2D already provides official lossless encode/decode helpers
        // (`b2StoreBodyId` / `b2LoadBodyId` / `b2StoreShapeId` /
        // `b2LoadShapeId`), so we just wrap them for hashing & null checks.
        // No type-punning UB.
        // ============================================================
        inline uint64_t b2_body_to_u64(b2BodyId v) noexcept { return b2StoreBodyId(v); }
        inline uint64_t b2_shape_to_u64(b2ShapeId v) noexcept { return b2StoreShapeId(v); }

        struct B2ShapeKeyHash
        {
            inline size_t operator()(b2ShapeId v) const noexcept
            {
                return hash<uint64_t>{}(b2_shape_to_u64(v));
            }
        };
        inline bool b2_body_eq(b2BodyId a, b2BodyId b) noexcept
        {
            return b2_body_to_u64(a) == b2_body_to_u64(b);
        }
        inline bool b2_shape_eq(b2ShapeId a, b2ShapeId b) noexcept
        {
            return b2_shape_to_u64(a) == b2_shape_to_u64(b);
        }
        inline bool b2_body_is_null(b2BodyId v) noexcept
        {
            return b2_body_to_u64(v) == 0;
        }
        inline bool b2_world_is_null(b2WorldId v) noexcept
        {
            return b2StoreWorldId(v) == 0;
        }

        // Box2D's b2CreateWorld / b2DestroyWorld touch a process-global
        // b2_worlds[] slot pool and global contact-register init without
        // any internal synchronization, so concurrent world creation
        // (e.g. multiple ECS worlds starting physics in parallel update
        // workers) races and corrupts per-world init. This serializes
        // only world lifecycle across all Physics2DUpdatingSystem
        // instances; per-world step/setter calls are independent once a
        // world is fully created.
        inline mutex& b2_world_lifecycle_mutex() noexcept
        {
            static mutex m;
            return m;
        }

        // ============================================================
        // Equality predicates for use as unordered_map KeyEqual.
        // (b2BodyId / b2ShapeId are C structs without operator==.)
        // ============================================================
        struct B2ShapeKeyEqual
        {
            inline bool operator()(b2ShapeId a, b2ShapeId b) const noexcept { return b2_shape_eq(a, b); }
        };

        // ============================================================
        // Polygon helpers for Collider::Mesh.
        // Box2D only offers convex polygons (up to b2_maxPolygonVertices),
        // so a mesh collider is decomposed: a single convex polygon when the
        // outline is convex and small enough, otherwise ear-cut triangles
        // attached as compound shapes on the same body.
        // ============================================================

        // Cross product of (b-a) x (c-b): > 0 left turn (CCW), < 0 right turn.
        inline float poly_cross(
            const math::vec2& a, const math::vec2& b, const math::vec2& c) noexcept
        {
            return (b.x - a.x) * (c.y - b.y) - (b.y - a.y) * (c.x - b.x);
        }

        // True when every turn has the same sign (collinear runs allowed).
        // Accepts either winding; duplicates/degenerates make it false.
        inline bool is_convex_polygon(const basic::vector<math::vec2>& pts) noexcept
        {
            const size_t n = pts.size();
            if (n < 3)
                return false;

            bool has_pos = false, has_neg = false;
            for (size_t i = 0; i < n; ++i)
            {
                const float cr = poly_cross(
                    pts[i], pts[(i + 1) % n], pts[(i + 2) % n]);
                if (cr > 0.00001f) has_pos = true;
                else if (cr < -0.00001f) has_neg = true;
                if (has_pos && has_neg)
                    return false;
            }
            return true;
        }

        // Signed area (shoelace); > 0 means CCW.
        inline float poly_signed_area(const basic::vector<math::vec2>& pts) noexcept
        {
            float area = 0.f;
            const size_t n = pts.size();
            for (size_t i = 0; i < n; ++i)
            {
                const math::vec2& a = pts[i];
                const math::vec2& b = pts[(i + 1) % n];
                area += a.x * b.y - b.x * a.y;
            }
            return area * 0.5f;
        }

        // Ear-clipping triangulation of a simple polygon (any winding).
        // Returns CCW triangles as index triples; degenerate ears are
        // skipped. An empty result means the outline is not usable.
        inline vector<array<int, 3>> triangulate_polygon(
            const basic::vector<math::vec2>& pts)
        {
            vector<array<int, 3>> triangles;

            const int n = static_cast<int>(pts.size());
            if (n < 3)
                return triangles;

            // Walk indices so that consecutive turns are left turns (CCW).
            vector<int> index(n);
            if (poly_signed_area(pts) >= 0.f)
                for (int i = 0; i < n; ++i) index[i] = i;
            else
                for (int i = 0; i < n; ++i) index[i] = n - 1 - i;

            constexpr float EAR_EPSILON = 0.00001f;

            auto is_ear = [&](size_t ear_pos) -> bool
            {
                const size_t m = index.size();
                const int ia = index[(ear_pos + m - 1) % m];
                const int ib = index[ear_pos];
                const int ic = index[(ear_pos + 1) % m];
                if (ia == ib || ib == ic || ia == ic)
                    return false;

                const math::vec2& a = pts[static_cast<size_t>(ia)];
                const math::vec2& b = pts[static_cast<size_t>(ib)];
                const math::vec2& c = pts[static_cast<size_t>(ic)];
                if (poly_cross(a, b, c) <= EAR_EPSILON)
                    return false; // reflex or degenerate corner

                // No other live vertex may lie inside triangle(a, b, c).
                for (int k = 0; k < static_cast<int>(index.size()); ++k)
                {
                    const int ik = index[static_cast<size_t>(k)];
                    if (ik == ia || ik == ib || ik == ic)
                        continue;
                    const math::vec2& p = pts[static_cast<size_t>(ik)];

                    const float d0 = poly_cross(a, b, p);
                    const float d1 = poly_cross(b, c, p);
                    const float d2 = poly_cross(c, a, p);
                    if (d0 >= -EAR_EPSILON && d1 >= -EAR_EPSILON && d2 >= -EAR_EPSILON)
                        return false; // inside (or on the boundary of) the ear
                }
                return true;
            };

            // Defensive iteration cap: a simple polygon always yields, but
            // self-intersecting input may stall the walk.
            const size_t max_steps = static_cast<size_t>(n) * static_cast<size_t>(n) * 2 + 8;
            size_t steps = 0;
            size_t pos = 0;
            while (index.size() > 3 && steps++ < max_steps)
            {
                if (is_ear(pos))
                {
                    const size_t prev = (pos + index.size() - 1) % index.size();
                    triangles.push_back({ index[prev], index[pos], index[(pos + 1) % index.size()] });
                    index.erase(index.begin() + static_cast<ptrdiff_t>(pos));
                    pos = prev % index.size();
                }
                else
                {
                    pos = (pos + 1) % index.size();
                }
            }

            if (index.size() == 3 && steps <= max_steps)
            {
                const math::vec2& a = pts[index[0]];
                const math::vec2& b = pts[index[1]];
                const math::vec2& c = pts[index[2]];
                if (poly_cross(a, b, c) > EAR_EPSILON)
                    triangles.push_back({ index[0], index[1], index[2] });
            }

            return triangles;
        }

        // Build the b2 shape id list for a scaled mesh outline. Convex &
        // small outlines become one polygon shape; anything else is
        // triangulated. Returns an empty vector when the outline is invalid
        // (fewer than 3 points / fully degenerate).
        inline vector<b2ShapeId> create_mesh_shapes(
            b2BodyId body, const b2ShapeDef* sdef,
            const basic::vector<math::vec2>& outline)
        {
            vector<b2ShapeId> shapes;

            if (outline.size() < 3)
                return shapes;

            if (is_convex_polygon(outline)
                && outline.size() <= static_cast<size_t>(B2_MAX_POLYGON_VERTICES))
            {
                vector<b2Vec2> pts(outline.size());
                for (size_t i = 0; i < outline.size(); ++i)
                    pts[i] = b2Vec2{ outline[i].x, outline[i].y };

                const b2Hull hull = b2ComputeHull(pts.data(), static_cast<int>(pts.size()));
                if (hull.count >= 3)
                {
                    const b2Polygon poly = b2MakePolygon(&hull, 0.f);
                    const b2ShapeId shape = b2CreatePolygonShape(body, sdef, &poly);
                    if (!b2_shape_eq(shape, b2_nullShapeId))
                        shapes.push_back(shape);
                }
                return shapes;
            }

            for (const auto& tri : triangulate_polygon(outline))
            {
                // triangulate_polygon emits CCW triples, as b2 wants them.
                const b2Vec2 tri_pts[3] = {
                    b2Vec2{ outline[static_cast<size_t>(tri[0])].x, outline[static_cast<size_t>(tri[0])].y },
                    b2Vec2{ outline[static_cast<size_t>(tri[1])].x, outline[static_cast<size_t>(tri[1])].y },
                    b2Vec2{ outline[static_cast<size_t>(tri[2])].x, outline[static_cast<size_t>(tri[2])].y },
                };
                const b2Hull hull = b2ComputeHull(tri_pts, 3);
                if (hull.count < 3)
                    continue; // degenerate triangle

                const b2Polygon poly = b2MakePolygon(&hull, 0.f);
                const b2ShapeId shape = b2CreatePolygonShape(body, sdef, &poly);
                if (!b2_shape_eq(shape, b2_nullShapeId))
                    shapes.push_back(shape);
            }
            return shapes;
        }

        // ============================================================
        // RAII guard for a woolang VM session: swaps the new VM in on
        // construction, and on destruction restores the prior VM *then*
        // closes the session VM (swap-back-before-close order, matching
        // jeecs_graphic_api_basic.cpp). Owns the VM, so every return path
        // after construction is leak-free.
        // ============================================================
        struct woort_vm_session_guard
        {
            woort_vm* m_prev;
            woort_vm* m_vm;
            explicit woort_vm_session_guard(woort_vm* next)
                : m_prev(woort_vm_swap(next)), m_vm(next) {
            }
            ~woort_vm_session_guard()
            {
                (void)woort_vm_swap(m_prev); // restore the prior VM first
                if (m_vm != nullptr)
                    woort_vm_close(m_vm);     // then release the session VM
            }
            JECS_DISABLE_MOVE_AND_COPY(woort_vm_session_guard);
        };

        // ============================================================
        // load_scene_physics_config_from_path: pure function that loads
        // and parses a woolang scene-physics config, returning nullopt
        // and logging on any failure.
        //
        // The script must return a struct of shape:
        //   { layers: vec<LayerInfo>, collide_groups: vec<CollideGroupInfo> }
        // where LayerInfo = { layerid: int, gravity: (real, real),
        //                     solver_substeps: int, enable_sleeping: bool,
        //                     enable_continuous: bool }
        //   (field order is significant) and CollideGroupInfo keeps its
        //   original layout: [filter_components, collide_mask].
        // ============================================================
        static optional<scene_physics_config> load_scene_physics_config_from_path(
            const string& path)
        {
            je_file_t* fp = je_file_open(path.c_str());
            if (fp == nullptr)
            {
                debug::logerr("Unable to open Physics2D scene config: '%s'.", path.c_str());
                return nullopt;
            }

            vector<char> buf(je_file_size(fp));
            je_file_read(buf.data(), sizeof(char), buf.size(), fp);
            je_file_close(fp);

            wo_CompileErrors* cerr = nullptr;
            woort_CodeEnv* const cenv = wo_load_binary(path.c_str(), buf.data(), buf.size(), &cerr);
            if (cenv == nullptr)
            {
                debug::logerr(
                    "Unable to parse Physics2D scene config '%s':\n%s.",
                    path.c_str(),
                    wo_get_compile_error(cerr, WO_PLAIM));
                wo_compile_errors_free(cerr);
                return nullopt;
            }

            scene_physics_config result{};
            woort_vm* const vmm = woort_vm_create();
            if (vmm == nullptr)
            {
                debug::logerr("Unable to resolve Physics2D scene config: failed to create VM.");
                woort_codeenv_drop(cenv);
                return nullopt;
            }

            // Run the entire parse under the session guard so the prior VM is
            // restored and the session VM is closed on every return path.
            woort_vm_session_guard vm_guard{ vmm };

            woort_value s;
            if (!woort_push_reserve(9, &s))
            {
                debug::logerr("Unable to resolve Physics2D scene config: stack overflow.");
                woort_codeenv_drop(cenv);
                return nullopt;
            }

            const woort_value result_struct = s + 0; // { layers, collide_groups }
            const woort_value layers_vec = s + 1;
            const woort_value groups_vec = s + 2;
            const woort_value layer_slot = s + 3; // reused per layer
            const woort_value gravity_slot = s + 4; // reused (vec2 = nested struct)
            const woort_value group_info = s + 5; // reused per collide group
            const woort_value filter_vec = s + 6; // array<(typeinfo, Requirement)>
            const woort_value filter_value = s + 7; // reused slot for current element
            const woort_value typeinfo_slot = s + 8; // reused (builder fn, then typeinfo)

            // Module init (@entry) runs the macro-generated top-level statements
            // that populate the layer/group registries; its return value is always
            // int 0, so the config itself comes from the exported builder function.
            woort_VmCallStatus status = woort_bootup(WOORT_IGNORE, cenv, false);
            if (status != WOORT_VM_CALL_STATUS_NORMAL)
            {
                debug::logerr(
                    "Unable to resolve Physics2D scene config '%s': %s.",
                    path.c_str(),
                    woort_vm_get_runtime_error(vmm));
                woort_codeenv_drop(cenv);
                return nullopt;
            }

            if (!woort_load_extern_const(
                    typeinfo_slot, cenv, "__je_physics2d_build_scene_config"))
            {
                debug::logerr(
                    "Unable to resolve Physics2D scene config '%s': missing builder "
                    "function `__je_physics2d_build_scene_config` (the config must end "
                    "with PHYSICS2D_COLLISIONS!).",
                    path.c_str());
                woort_codeenv_drop(cenv);
                return nullopt;
            }

            status = woort_invoke(result_struct, typeinfo_slot);
            if (status != WOORT_VM_CALL_STATUS_NORMAL)
            {
                debug::logerr(
                    "Unable to resolve Physics2D scene config '%s': %s.",
                    path.c_str(),
                    woort_vm_get_runtime_error(vmm));
                woort_codeenv_drop(cenv);
                return nullopt;
            }

            // Unpack the two top-level fields of the returned struct.
            woort_struct_get(layers_vec, result_struct, 0);
            woort_struct_get(groups_vec, result_struct, 1);

            // ---- Layers ----
            const size_t layer_count = woort_vec_len(layers_vec);
            result.layers.clear();
            result.layers.reserve(layer_count);
            for (size_t i = 0; i < layer_count; ++i)
            {
                (void)woort_vec_get(layer_slot, layers_vec, i);

                scene_physics_config::layer_info info{};
                info.layerid = static_cast<size_t>(woort_struct_get_int(layer_slot, 0));

                // Field 1: gravity (vec2 → nested struct, fields 0/1 = x/y).
                woort_struct_get(gravity_slot, layer_slot, 1);
                info.gravity = math::vec2(
                    woort_struct_get_float(gravity_slot, 0),
                    woort_struct_get_float(gravity_slot, 1));
                info.substeps = static_cast<size_t>(woort_struct_get_int(layer_slot, 2));
                info.sleep = woort_struct_get_bool(layer_slot, 3);
                info.continuous = woort_struct_get_bool(layer_slot, 4);
                result.layers.push_back(info);
            }

            if (result.layers.empty())
            {
                debug::logwarn(
                    "Physics2D scene config '%s' declared no layers; at least one is required.",
                    path.c_str());
            }

            // ---- Collide groups (shared by every layer) ----
            size_t configed = woort_vec_len(groups_vec);
            if (configed > MAX_GROUP_COUNT)
            {
                debug::logwarn(
                    "Physics2D collision groups are limited to %zu; %zu provided in '%s', extras ignored.",
                    MAX_GROUP_COUNT, configed, path.c_str());
                configed = MAX_GROUP_COUNT;
            }
            result.collide_groups.m_count = configed;

            for (size_t i = 0; i < configed; ++i)
            {
                auto& group = result.collide_groups.m_groups[i];

                (void)woort_vec_get(group_info, groups_vec, i);
                // First struct field: filter list of (typeinfo, Requirement)
                woort_struct_get(filter_vec, group_info, 0);

                const size_t filter_count = woort_vec_len(filter_vec);
                group.m_filters.clear();
                group.m_filters.reserve(filter_count);

                for (size_t j = filter_count; j > 0; --j)
                {
                    // Read in reverse so the reused slot has the expected value at the end.
                    (void)woort_vec_get(filter_value, filter_vec, j - 1);

                    woort_value requirement_slot = filter_value;
                    woort_struct_get(typeinfo_slot, filter_value, 0); // typeinfo
                    woort_struct_get(requirement_slot, filter_value, 1); // Requirement

                    group.m_filters.push_back(group_filter_rule{
                        static_cast<const je_type_info_t*>(woort_pointer(typeinfo_slot)),
                        static_cast<je_component_requirement_kind_t>(woort_int(requirement_slot)),
                        });
                }

                // Second struct field: collide mask.
                group.m_collide_mask = static_cast<uint16_t>(woort_struct_get_int(group_info, 1));
            }

            woort_codeenv_drop(cenv);
            return result;
        }

        // ============================================================
        // Compute self category/mask bits for an entity, given a group table.
        // categoryBits = OR of (1 << i) for each group i the entity matches.
        // maskBits      = OR of each matched group's collide_mask.
        // ============================================================
        inline void compute_collision_filter(
            const collision_group_table& table,
            const game_entity& e,
            uint64_t& out_category,
            uint64_t& out_mask)
        {
            uint64_t cat = 0;
            uint64_t msk = 0;
            for (size_t i = 0; i < table.m_count; ++i)
            {
                const auto& g = table.m_groups[i];
                bool matches = true;
                for (const auto& f : g.m_filters)
                {
                    assert(f.m_requirement == JE_COMPONENT_REQUIRE_CONTAINS
                        || f.m_requirement == JE_COMPONENT_REQUIRE_EXCEPT);

                    const bool has = je_ecs_world_entity_component_get(&e._m_raw, f.m_type->m_id) != nullptr;
                    if ((f.m_requirement == JE_COMPONENT_REQUIRE_CONTAINS) != has)
                    {
                        matches = false;
                        break;
                    }
                }
                if (matches)
                {
                    cat |= (uint64_t(1) << i);
                    msk |= uint64_t(g.m_collide_mask);
                }
            }
            out_category = cat;
            out_mask = msk;
        }
    }

    size_t B2BodyKeyHash::operator()(b2BodyId v) const noexcept
    {
        return hash<uint64_t>{}(b2_body_to_u64(v));
    }
    bool B2BodyKeyEqual::operator()(b2BodyId a, b2BodyId b) const noexcept
    {
        return b2_body_eq(a, b);
    }
}

namespace jeecs::physics
{
    using namespace slice_requirement;

    namespace
    {
        // ------------------------------------------------------------
        // Helpers
        // ------------------------------------------------------------
        inline bool need_update_vec2(const b2Vec2& a, const math::vec2& b) noexcept
        {
            return !math::almost_equal(a.x, b.x) || !math::almost_equal(a.y, b.y);
        }
        inline bool need_update_float(float a, float b) noexcept
        {
            return !math::almost_equal(a, b);
        }

        // Resolve final body pose (world-space) from Translation + Offset components.
        inline void compute_body_pose(
            const Transform::Translation& trans,
            const Physics2D::Offset::Position* opos,
            const Physics2D::Offset::Rotation* orot,
            math::vec2& out_pos,
            float& out_rot_deg)
        {
            const math::vec2 offset_pos = opos ? opos->value : math::vec2(0.f);
            const float      extra_rot = orot ? orot->degree : 0.f;

            const float world_rot_deg =
                trans.world_rotation.euler_angle().z + extra_rot;

            // Rotate the local offset into world space, then add to world position.
            const math::vec3 rotated = math::quat::euler(0.f, 0.f, world_rot_deg)
                * math::vec3(offset_pos.x, offset_pos.y, 0.f);

            out_pos = math::vec2(trans.world_position.x + rotated.x,
                trans.world_position.y + rotated.y);
            out_rot_deg = world_rot_deg;
        }

        // ------------------------------------------------------------
        // CollisionResult::contacts writer
        // ------------------------------------------------------------
        // Writes the list in place: a slot is matched by other_body_id, so the
        // per-Contact `points` buffers survive frame to frame and a steady
        // scene allocates nothing.
        // ------------------------------------------------------------
        struct contact_list_writer
        {
            basic::vector<Physics2D::CollisionResult::Contact>& m_contacts;
            // Slots before this index are written for the current frame; the
            // rest are leftovers of the previous frame, reused before growing.
            size_t                                             m_written;

            // Refill: every existing slot is a leftover.
            contact_list_writer(
                basic::vector<Physics2D::CollisionResult::Contact>& contacts) noexcept
                : m_contacts(contacts)
                , m_written(0)
            {
            }

            // Claims the slot of the pair with `other_body_id`; a reused slot
            // has its points cleared (keeping the buffer). The reference is
            // invalidated by a later claim that grows the list.
            Physics2D::CollisionResult::Contact& claim(uint64_t other_body_id)
            {
                for (size_t i = 0; i < m_written; ++i)
                {
                    if (m_contacts.begin()[i].other_body_id == other_body_id)
                        return m_contacts.begin()[i];
                }

                Physics2D::CollisionResult::Contact& contact =
                    m_written < m_contacts.size()
                    ? m_contacts.begin()[m_written]
                    : m_contacts.emplace_back();
                m_written += 1;

                contact.other_body_id = other_body_id;
                contact.points.clear();
                return contact;
            }

            // Drops the leftover slots that were not reclaimed.
            void finish() noexcept
            {
                while (m_contacts.size() > m_written)
                    m_contacts.pop_back();
            }
        };

        // ------------------------------------------------------------
        // Ray cast callback: collects every shape along the ray without
        // clipping; duplicates for one body keep the nearest hit and the
        // caller sorts the final hits by distance.
        // ------------------------------------------------------------
        struct ray_cast_context
        {
            const Physics2DUpdatingSystem::PhysicsWorld* world;
            basic::vector<Physics2D::RayResult::RayHit>*  hits;
            float                                        length;
        };

        inline void set_ray_hit(
            Physics2D::RayResult::RayHit& hit,
            uint64_t other_body_id, float distance,
            b2Vec2 point, b2Vec2 normal)
        {
            hit.other_body_id = other_body_id;
            hit.point = math::vec2(point.x, point.y);
            hit.normal = math::vec2(normal.x, normal.y);
            hit.distance = distance;
        }

        float ray_cast_callback(
            b2ShapeId shape_id, b2Vec2 point, b2Vec2 normal,
            float fraction, void* context)
        {
            auto& ctx = *static_cast<ray_cast_context*>(context);

            // Ignore initial overlap (fraction 0), same as b2World_CastRayClosest.
            if (fraction <= 0.f)
                return -1.f;

            const b2BodyId hit_body = b2Shape_GetBody(shape_id);
            const uint64_t hit_body_id = physics2d_detail::b2_body_to_u64(hit_body);
            assert(ctx.world->bodies.find(hit_body) != ctx.world->bodies.end());

            const float distance = fraction * ctx.length;

            // One RayHit per body along the ray; compound shapes report
            // several shapes on one body, so keep only the nearest hit.
            for (Physics2D::RayResult::RayHit& existing : *ctx.hits)
            {
                if (existing.other_body_id != hit_body_id)
                    continue;
                if (distance < existing.distance)
                    set_ray_hit(existing, hit_body_id, distance, point, normal);
                return 1.0f;
            }

            Physics2D::RayResult::RayHit& hit = ctx.hits->emplace_back();
            set_ray_hit(hit, hit_body_id, distance, point, normal);

            // 1 = keep the ray unclipped so later shapes along it are visited.
            return 1.0f;
        }
    }

    Physics2DUpdatingSystem::Physics2DUpdatingSystem(game_world w)
        : game_system(w)
        , m_frame(0)
        , m_scene_config()
        , m_config_loaded(false)
    {
    }

    Physics2DUpdatingSystem::PhysicsWorld::~PhysicsWorld()
    {
        if (!physics2d_detail::b2_world_is_null(world))
        {
            const lock_guard b2_world_lock(
                physics2d_detail::b2_world_lifecycle_mutex());
            b2DestroyWorld(world);
        }
    }

    Physics2DUpdatingSystem::~Physics2DUpdatingSystem()
    {
        // Worlds release their b2 slot in ~PhysicsWorld, which also covers
        // the runtime-dropped worlds of the phase_sync_worlds map swap.
    }

    unordered_map<size_t, unique_ptr<Physics2DUpdatingSystem::PhysicsWorld>> Physics2DUpdatingSystem::phase_sync_worlds()
    {
        unordered_map<size_t, unique_ptr<PhysicsWorld>> this_frame;

        // ---- Resolve the scene config from the (single) Physics2D::Scene entity. ----
        string current_path;
        size_t      scene_count = 0;
        for (auto&& [e, scene] :
            query_entity<view typesof(Physics2D::Scene&)>())
        {
            if (++scene_count == 1 && scene.physics_config.has_resource())
            {
                auto path_opt = scene.physics_config.get_path();
                if (path_opt.has_value())
                    current_path = path_opt.value();
            }
        }

        if (scene_count == 0)
        {
            // No scene config present: tear down everything and drop the cache.
            m_config_loaded = false;
            m_loaded_config_path.clear();
            m_scene_config = {};
            return this_frame;
        }
        if (scene_count > 1)
        {
            debug::logerr(
                "Multiple Physics2D::Scene entities found (%zu); only the first will be used.",
                scene_count);
        }

        // Reload only when the referenced path changes (or on first use).
        if (current_path != m_loaded_config_path)
        {
            if (current_path.empty())
            {
                m_config_loaded = false;
                m_loaded_config_path.clear();
                m_scene_config = {};
            }
            else
            {
                auto loaded =
                    physics2d_detail::load_scene_physics_config_from_path(current_path);
                if (loaded.has_value())
                {
                    m_scene_config = std::move(loaded.value());
                    m_config_loaded = true;
                }

                // Remember the bad path so we don't retry every frame,
                // but keep the previously loaded config (if any) alive.
                m_loaded_config_path = current_path;
            }
        }

        if (!m_config_loaded || m_scene_config.layers.empty())
            return this_frame;

        // ---- Build / reuse one b2World per declared layer. ----
        // Each layer carries its own user-declared id (layerid), which is
        // what Rigidbody::layerid binds to — independent of declaration order.
        for (const auto& layer : m_scene_config.layers)
        {
            const size_t lid = layer.layerid;

            if (this_frame.find(lid) != this_frame.end())
            {
                debug::logerr(
                    "Duplicate Physics2D layer id: %zu, the second declaration is ignored.", lid);
                continue;
            }

            auto prev_it = m_worlds.find(lid);
            unique_ptr<PhysicsWorld> pw;
            if (prev_it == m_worlds.end())
            {
                pw = make_unique<PhysicsWorld>();
                b2WorldDef wdef = b2DefaultWorldDef();
                pw->layerid = lid;

                pw->gravity_snap = layer.gravity;
                pw->substeps_snap = layer.substeps;
                pw->sleep_snap = layer.sleep;
                pw->continuous_snap = layer.continuous;

                // Serialize world creation + initial config: b2CreateWorld
                // races on Box2D's global slot pool when several ECS worlds
                // boot physics on parallel workers in the same frame.
                {
                    const lock_guard b2_world_lock(
                        physics2d_detail::b2_world_lifecycle_mutex());
                    pw->world = b2CreateWorld(&wdef);
                    b2World_SetGravity(pw->world, b2Vec2{ layer.gravity.x, layer.gravity.y });
                    b2World_EnableSleeping(pw->world, layer.sleep);
                    b2World_EnableContinuous(pw->world, layer.continuous);
                }
            }
            else
            {
                pw = std::move(prev_it->second);
                // (prev_it entry is left empty; m_worlds is replaced at end of frame.)
            }

            // The collision-group table is shared across all layers.
            pw->groups = m_scene_config.collide_groups;

            // Diff config & apply.
            if (need_update_vec2(b2World_GetGravity(pw->world), layer.gravity))
            {
                b2World_SetGravity(pw->world, b2Vec2{ layer.gravity.x, layer.gravity.y });
                // Awake every body so the new gravity takes effect immediately.
                for (auto& [_, rec] : pw->bodies)
                    b2Body_SetAwake(rec.body, true);
            }
            if (pw->sleep_snap != layer.sleep)
            {
                b2World_EnableSleeping(pw->world, layer.sleep);
                pw->sleep_snap = layer.sleep;
            }
            if (pw->continuous_snap != layer.continuous)
            {
                b2World_EnableContinuous(pw->world, layer.continuous);
                pw->continuous_snap = layer.continuous;
            }
            pw->substeps_snap = layer.substeps;

            this_frame.emplace(lid, std::move(pw));
        }

        return this_frame;
    }

    void Physics2DUpdatingSystem::phase_sync_bodies_in(
        unordered_map<size_t, unique_ptr<Physics2DUpdatingSystem::PhysicsWorld>>& this_frame)
    {
        // Listed anew below: a body swept since the last frame must not stay.
        for (auto& [_, pw] : this_frame)
            pw->trigger_bodies.clear();

        for (auto&& [
            e, trans, rb, dyn, kinem, bullet,
            lockx, locky, lockr,
            lvel, avel, ldamp, adamp, gscale,
            box, circle, capsule, mesh,
            density, friction, restitution, trigger,
            opos, orot
        ] : query_entity <
            view typesof(
                Transform::Translation&,
                Physics2D::Rigidbody&,
                Physics2D::DynamicBody*,
                Physics2D::KinematicBody*,
                Physics2D::Bullet*,
                Physics2D::LockTranslationX*,
                Physics2D::LockTranslationY*,
                Physics2D::LockRotation*,
                Physics2D::LinearVelocity*,
                Physics2D::AngularVelocity*,
                Physics2D::LinearDamping*,
                Physics2D::AngularDamping*,
                Physics2D::GravityScale*,
                Physics2D::Collider::Box*,
                Physics2D::Collider::Circle*,
                Physics2D::Collider::Capsule*,
                Physics2D::Collider::Mesh*,
                Physics2D::Density*,
                Physics2D::Friction*,
                Physics2D::Restitution*,
                Physics2D::IsTrigger*,
                Physics2D::Offset::Position*,
                Physics2D::Offset::Rotation*
            ),
            anyof typesof(
                Physics2D::Collider::Box,
                Physics2D::Collider::Circle,
                Physics2D::Collider::Capsule,
                Physics2D::Collider::Mesh
            )
        > ())
        {
            auto world_it = this_frame.find(rb.layerid);
            if (world_it == this_frame.end() || world_it->second == nullptr)
            {
                debug::logerr(
                    "Rigidbody belongs to layer %zu, but the Physics2D scene config does not "
                    "define a layer with that index (declared layer count: %zu).",
                    rb.layerid, m_scene_config.layers.size());
                continue;
            }
            PhysicsWorld* pw = world_it->second.get();

            // Resolve final pose.
            math::vec2 want_pos;
            float       want_rot_deg;
            compute_body_pose(trans, opos, orot, want_pos, want_rot_deg);

            // Locate-or-create the BodyRecord by the stable body_id published
            // on the Rigidbody. Matching by entity handle would recreate the
            // b2Body (changing body_id) whenever the entity migrates archetype
            // or is moved by defragmentation.
            PhysicsWorld::BodyRecord* rec = nullptr;
            if (rb.body_id != 0)
            {
                auto found = pw->bodies.find(b2LoadBodyId(rb.body_id));
                // A record already seen this frame belongs to another entity
                // (e.g. a stale body_id left over from a destroyed world
                // whose slot was reused); do not bind to it.
                if (found != pw->bodies.end() && found->second.last_seen_frame != m_frame)
                    rec = &found->second;
            }

            if (rec == nullptr)
            {
                // First time we see this entity (or its old body was swept):
                // create the b2Body. It starts static; its type is set below
                // together with the other state derived from the component set.
                b2BodyDef bdef = b2DefaultBodyDef();
                bdef.position = b2Vec2{ want_pos.x, want_pos.y };
                bdef.rotation = b2MakeRot(want_rot_deg * math::DEG2RAD);

                b2BodyId new_body = b2CreateBody(pw->world, &bdef);
                if (physics2d_detail::b2_body_is_null(new_body))
                {
                    debug::logerr("b2CreateBody failed for entity on layer %zu.", rb.layerid);
                    continue;
                }

                PhysicsWorld::BodyRecord nr{};
                nr.entity = e;
                nr.body = new_body;
                nr.shape = b2_nullShapeId;
                auto inserted = pw->bodies.emplace(new_body, std::move(nr));
                rec = &inserted.first->second;

                // Publish the stable body_id so any system phase (including
                // ones running before the next PhysicsUpdate) can use it as a
                // cross-frame identifier when looking up result components.
                // A record found above was located through this very id, so
                // only a new body needs it written.
                rb.body_id = physics2d_detail::b2_body_to_u64(rec->body);
            }
            rec->last_seen_frame = m_frame;
            // The handle only changes when defragmentation moved the entity.
            if (rec->entity != e)
                rec->entity = e;

            // Memo of the pose the entity expresses for the body this frame.
            // phase_sync_bodies_out compares the simulated pose against it.
            if (rec->synced_pos != want_pos)
                rec->synced_pos = want_pos;
            if (rec->synced_rot_deg != want_rot_deg)
                rec->synced_rot_deg = want_rot_deg;

            // The entity's component storage moved since the last frame (a
            // new record counts as moved): an ArchType migration (its
            // component set changed) or a defragmentation relocation.
            const bool components_moved = rec->rigidbody_address != &rb;
            if (components_moved)
                rec->rigidbody_address = &rb;

            const b2BodyId body = rec->body;

            // State derived from WHICH components the entity has cannot
            // change unless the component set changed, so it is set when the
            // storage moved and left alone otherwise: body type, bullet and
            // fixed rotation (the collision-group filter follows the same
            // rule further below). The address also changes on a pure
            // defragmentation move; re-applying unchanged values is harmless.
            if (components_moved)
            {
                // BodyType resolution.
                b2BodyType want_type = b2_staticBody;
                if (dyn && kinem)
                {
                    e.remove_component<Physics2D::KinematicBody>();
                    debug::logerr(
                        "Entity has both DynamicBody and KinematicBody; remove KinematicBody.");

                    want_type = b2_dynamicBody;
                }
                else if (dyn)
                    want_type = b2_dynamicBody;
                else if (kinem)
                    want_type = b2_kinematicBody;

                b2Body_SetType(body, want_type);
                b2Body_SetBullet(body, bullet != nullptr);
                b2Body_SetFixedRotation(body, lockr != nullptr);
                if (lockr != nullptr)
                    b2Body_SetAwake(body, true);
            }

            // Velocity / damping / gravity scale.
            if (lvel)
            {
                const b2Vec2 want_lv{ lvel->value.x, lvel->value.y };
                if (need_update_vec2(b2Body_GetLinearVelocity(body), lvel->value))
                    b2Body_SetLinearVelocity(body, want_lv);
            }
            if (avel)
            {
                if (need_update_float(b2Body_GetAngularVelocity(body), avel->value))
                    b2Body_SetAngularVelocity(body, avel->value);
            }
            if (ldamp)
            {
                if (need_update_float(b2Body_GetLinearDamping(body), ldamp->value))
                    b2Body_SetLinearDamping(body, ldamp->value);
            }
            if (adamp)
            {
                if (need_update_float(b2Body_GetAngularDamping(body), adamp->value))
                    b2Body_SetAngularDamping(body, adamp->value);
            }
            if (gscale)
            {
                if (need_update_float(b2Body_GetGravityScale(body), gscale->value))
                    b2Body_SetGravityScale(body, gscale->value);
            }

            // Pose.
            const bool pos_changed = need_update_vec2(
                b2Body_GetPosition(body), want_pos);
            const bool rot_changed = need_update_float(
                b2Rot_GetAngle(b2Body_GetRotation(body)) * math::RAD2DEG, want_rot_deg);
            if (pos_changed || rot_changed)
            {
                b2Body_SetTransform(
                    body,
                    b2Vec2{ want_pos.x, want_pos.y },
                    b2MakeRot(want_rot_deg * math::DEG2RAD));
                b2Body_SetAwake(body, true);
            }

            // ---- Fixture rebuild decision ----
            const float want_density = density ? density->value : 0.f;
            const float want_friction = friction ? friction->value : 0.f;
            const float want_restitution = restitution ? restitution->value : 0.f;
            const bool  want_trigger = trigger != nullptr;

            PhysicsWorld::BodyRecord::ShapeKind want_kind =
                PhysicsWorld::BodyRecord::ShapeKind::NONE;
            if (box)     want_kind = PhysicsWorld::BodyRecord::ShapeKind::BOX;
            else if (circle)  want_kind = PhysicsWorld::BodyRecord::ShapeKind::CIRCLE;
            else if (capsule) want_kind = PhysicsWorld::BodyRecord::ShapeKind::CAPSULE;
            else if (mesh)    want_kind = PhysicsWorld::BodyRecord::ShapeKind::MESH;

            bool force_rebuild = (rec->cached_kind != want_kind);
            if (!force_rebuild)
            {
                // Diff geometry.
                switch (want_kind)
                {
                case PhysicsWorld::BodyRecord::ShapeKind::BOX:
                    if (rec->cached_box_size != box->size) force_rebuild = true;
                    break;
                case PhysicsWorld::BodyRecord::ShapeKind::CIRCLE:
                    if (rec->cached_circle_r != circle->radius) force_rebuild = true;
                    break;
                case PhysicsWorld::BodyRecord::ShapeKind::CAPSULE:
                    if (rec->cached_capsule_r != capsule->radius
                        || rec->cached_capsule_h != capsule->height) force_rebuild = true;
                    break;
                case PhysicsWorld::BodyRecord::ShapeKind::MESH:
                    if (rec->cached_mesh_vertices.size()
                        != mesh->vertices.points.size())
                    {
                        force_rebuild = true;
                    }
                    else
                    {
                        for (size_t vi = 0; vi < mesh->vertices.points.size(); ++vi)
                        {
                            if (!math::almost_equal(
                                    rec->cached_mesh_vertices[vi].x,
                                    mesh->vertices.points[vi].x)
                                || !math::almost_equal(
                                    rec->cached_mesh_vertices[vi].y,
                                    mesh->vertices.points[vi].y))
                            {
                                force_rebuild = true;
                                break;
                            }
                        }
                    }
                    break;
                default: break;
                }
                if (!force_rebuild)
                {
                    if (rec->cached_density != want_density
                        || rec->cached_friction != want_friction
                        || rec->cached_restitution != want_restitution
                        || rec->cached_trigger != want_trigger)
                        force_rebuild = true;
                }
            }

            if (force_rebuild)
            {
                // Destroy old shape(s) if any.
                if (!physics2d_detail::b2_shape_eq(rec->shape, b2_nullShapeId))
                    b2DestroyShape(rec->shape, true);
                for (b2ShapeId mesh_shape : rec->mesh_shapes)
                    if (!physics2d_detail::b2_shape_eq(mesh_shape, b2_nullShapeId))
                        b2DestroyShape(mesh_shape, true);
                rec->mesh_shapes.clear();

                b2ShapeDef sdef = b2DefaultShapeDef();
                sdef.density = want_density;
                sdef.material.friction = want_friction;
                sdef.material.restitution = want_restitution;
                sdef.isSensor = want_trigger;
                // Box2D only reports sensor overlaps when both the sensor and
                // the visitor have sensor events enabled; enable it on every
                // shape so any body can be detected by an IsTrigger volume.
                // We read the overlap snapshot only (never sensor events).
                sdef.enableSensorEvents = true;

                b2ShapeId new_shape = b2_nullShapeId;
                switch (want_kind)
                {
                case PhysicsWorld::BodyRecord::ShapeKind::BOX:
                {
                    b2Polygon box_poly = b2MakeBox(
                        abs(box->size.x) * 0.5f,
                        abs(box->size.y) * 0.5f);
                    new_shape = b2CreatePolygonShape(body, &sdef, &box_poly);
                    rec->cached_box_size = box->size;
                    break;
                }
                case PhysicsWorld::BodyRecord::ShapeKind::CIRCLE:
                {
                    b2Circle c;
                    c.center = b2Vec2{ 0.f, 0.f };
                    c.radius = abs(circle->radius);
                    new_shape = b2CreateCircleShape(body, &sdef, &c);
                    rec->cached_circle_r = circle->radius;
                    break;
                }
                case PhysicsWorld::BodyRecord::ShapeKind::CAPSULE:
                {
                    const float r = abs(capsule->radius) ;
                    const float h = abs(capsule->height) * 0.5f;
                    b2Capsule cap;
                    cap.radius = r;
                    // Two center points symmetric about origin; total height = 2h.
                    if (h > r)
                    {
                        cap.center1 = b2Vec2{ 0.f,  h - r };
                        cap.center2 = b2Vec2{ 0.f, -h + r };
                    }
                    else
                    {
                        // Capsule degenerates to a circle.
                        cap.center1 = b2Vec2{ 0.f, 0.f };
                        cap.center2 = b2Vec2{ 0.f, 0.f };
                    }
                    new_shape = b2CreateCapsuleShape(body, &sdef, &cap);
                    rec->cached_capsule_r = capsule->radius;
                    rec->cached_capsule_h = capsule->height;
                    break;
                }
                case PhysicsWorld::BodyRecord::ShapeKind::MESH:
                {
                    // Scale the outline by Offset::Scale, then decompose
                    // into convex parts (compound shapes on one body).
                    basic::vector<math::vec2> outline;
                    for (const math::vec2& p : mesh->vertices.points)
                        outline.push_back(math::vec2(p.x, p.y));

                    rec->mesh_shapes = physics2d_detail::create_mesh_shapes(
                        body, &sdef, outline);

                    if (rec->mesh_shapes.empty())
                        debug::logerr(
                            "Physics2D::Collider::Mesh: outline with %zu vertices "
                            "could not be converted to any convex shape (need a "
                            "simple polygon with 3+ vertices).",
                            mesh->vertices.points.size());

                    rec->cached_mesh_vertices.clear();
                    for (const math::vec2& p : mesh->vertices.points)
                        rec->cached_mesh_vertices.push_back(p);
                    break;
                }
                default:
                    assert(false && "Unreachable: want_kind must be set by anyof constraint.");
                    break;
                }

                rec->shape = new_shape;
                rec->cached_kind = want_kind;
                rec->cached_density = want_density;
                rec->cached_friction = want_friction;
                rec->cached_restitution = want_restitution;
                rec->cached_trigger = want_trigger;
            }

            // Collision-group filter (categoryBits/maskBits): after a
            // rebuild, and whenever the entity's component storage moved.
            // b2Shape_SetFilter ignores an unchanged filter, so a pure
            // defragmentation move costs only the recomputation.
            if (force_rebuild || components_moved)
            {
                uint64_t cat = 0, msk = 0;
                physics2d_detail::compute_collision_filter(pw->groups, e, cat, msk);
                b2Filter filter{};
                filter.categoryBits = cat;
                filter.maskBits = msk;
                if (!physics2d_detail::b2_shape_eq(rec->shape, b2_nullShapeId))
                    b2Shape_SetFilter(rec->shape, filter);
                for (b2ShapeId mesh_shape : rec->mesh_shapes)
                    b2Shape_SetFilter(mesh_shape, filter);
            }

            if (rec->cached_trigger)
                pw->trigger_bodies.push_back(body);
        }
    }

    void Physics2DUpdatingSystem::phase_step(
        unordered_map<size_t, unique_ptr<Physics2DUpdatingSystem::PhysicsWorld>>& this_frame)
    {
        vector<PhysicsWorld*> worlds;
        worlds.reserve(this_frame.size());
        for (auto& [_, pw] : this_frame) worlds.push_back(pw.get());

        const float    dt = deltatime();
        const uint64_t frame = m_frame;

        ::parallel_foreach(
            worlds.begin(), worlds.end(),
            [dt, frame](PhysicsWorld* pw)
            {
                // Sweep dead bodies (records not refreshed this frame) before
                // stepping: the step's sensor-overlap snapshot drops a
                // destroyed shape only at the next step, so sweeping after
                // it would hand phase_collect_contacts shapes that no longer
                // resolve to a live record.
                pw->dead_scratch.clear();
                for (auto& [bid, rec] : pw->bodies)
                    if (rec.last_seen_frame != frame)
                        pw->dead_scratch.push_back(bid);
                for (b2BodyId dead : pw->dead_scratch)
                {
                    pw->bodies.erase(dead);
                    b2DestroyBody(dead);
                }

                const int substeps = static_cast<int>(
                    pw->substeps_snap == 0 ? 1 : pw->substeps_snap);
                b2World_Step(pw->world, dt, substeps);
            });
    }

    void Physics2DUpdatingSystem::phase_sync_bodies_out()
    {
        for (auto&& [
            e, trans, localpos, localrot,
            rb, lvel, avel,
            lockx, locky, lockr,
            opos, orot
        ] : query_entity<view typesof(
            Transform::Translation&,
            Transform::LocalPosition&,
            Transform::LocalRotation&,
            Physics2D::Rigidbody&,
            Physics2D::LinearVelocity*,
            Physics2D::AngularVelocity*,
            Physics2D::LockTranslationX*,
            Physics2D::LockTranslationY*,
            Physics2D::LockRotation*,
            Physics2D::Offset::Position*,
            Physics2D::Offset::Rotation*
        )>())
        {
            auto world_it = m_worlds.find(rb.layerid);
            if (world_it == m_worlds.end())
                continue;
            PhysicsWorld* pw = world_it->second.get();

            // Find this entity's BodyRecord by the stable body_id.
            PhysicsWorld::BodyRecord* rec = nullptr;
            if (rb.body_id != 0)
            {
                auto found = pw->bodies.find(b2LoadBodyId(rb.body_id));
                // A stale body_id (e.g. left by a destroyed world whose slot
                // got reused) may match a record owned by another entity.
                if (found != pw->bodies.end() && found->second.entity == e)
                    rec = &found->second;
            }
            if (rec == nullptr)
                continue;

            const b2BodyId body = rec->body;

            const bool lock_x = lockx != nullptr;
            const bool lock_y = locky != nullptr;

            // Write the pose back only when the simulation moved the body
            // away from the pose the entity expressed this frame (memoized in
            // phase_sync_bodies_in): a static or sleeping body, or one
            // phase_sync_bodies_in just teleported, leaves the transform
            // components untouched.
            const b2Vec2 body_pos = b2Body_GetPosition(body);
            const float  body_rot_deg =
                b2Rot_GetAngle(b2Body_GetRotation(body)) * math::RAD2DEG;

            if (need_update_vec2(body_pos, rec->synced_pos)
                || need_update_float(body_rot_deg, rec->synced_rot_deg))
            {
                // Recover the local offset rotation that was applied on the way in,
                // so the rotation we write back is the entity's own (without offset).
                const float extra_rot = orot ? orot->degree : 0.f;
                const math::vec2 offset_pos = opos ? opos->value : math::vec2(0.f);
                const float entity_rot_deg = body_rot_deg - extra_rot;

                // Rotate offset back into local space to subtract from world pos.
                const math::vec3 rotated = math::quat::euler(0.f, 0.f, entity_rot_deg)
                    * math::vec3(offset_pos.x, offset_pos.y, 0.f);

                const float out_x = lock_x ? trans.world_position.x : (body_pos.x - rotated.x);
                const float out_y = lock_y ? trans.world_position.y : (body_pos.y - rotated.y);

                trans.set_global_position(
                    math::vec3(out_x, out_y, trans.world_position.z),
                    &localpos, &localrot);

                if (!lockr)
                {
                    auto euler = trans.world_rotation.euler_angle();
                    euler.z = entity_rot_deg;
                    trans.set_global_rotation(math::quat::euler(euler), &localrot);
                }
            }

            // Velocities mirror the simulation; written only when they changed.
            if (lvel)
            {
                const b2Vec2 lv = b2Body_GetLinearVelocity(body);
                const b2Vec2 out_lv{
                    lock_x ? 0.f : lv.x,
                    lock_y ? 0.f : lv.y};
                if (need_update_vec2(out_lv, lvel->value))
                    lvel->value = math::vec2(out_lv.x, out_lv.y);
            }
            if (avel)
            {
                const float out_av = lockr ? 0.f : b2Body_GetAngularVelocity(body);
                if (need_update_float(out_av, avel->value))
                    avel->value = out_av;
            }
        }
    }

    void Physics2DUpdatingSystem::phase_collect_contacts()
    {
        using Contact = Physics2D::CollisionResult::Contact;
        using ContactPoint = Physics2D::CollisionResult::ContactPoint;

        // ---- Solid contacts ----
        // Both sides of a contact read it from their own Box2D contact list,
        // so the result is symmetric without any intermediate table.
        // Rigidbody is optional so an entity that lost its Rigidbody still
        // gets its CollisionResult cleared instead of keeping stale contacts.
        for (auto&& [e, rb, cr] : query_entity<view typesof(
            Physics2D::Rigidbody*,
            Physics2D::CollisionResult&
        )>())
        {
            contact_list_writer writer(cr.contacts);

            PhysicsWorld::BodyRecord* rec = nullptr;
            if (rb != nullptr && rb->body_id != 0)
            {
                auto world_it = m_worlds.find(rb->layerid);
                if (world_it != m_worlds.end())
                {
                    auto found = world_it->second->bodies.find(b2LoadBodyId(rb->body_id));
                    // A stale body_id (e.g. left by a destroyed world whose slot
                    // got reused) may match a record owned by another entity.
                    if (found != world_it->second->bodies.end() && found->second.entity == e)
                        rec = &found->second;
                }
            }

            // Sensors never take part in contacts; their overlaps are
            // delivered by the trigger pass below.
            if (rec != nullptr && !rec->cached_trigger)
            {
                const b2BodyId self_body = rec->body;
                const int cap = b2Body_GetContactCapacity(self_body);
                if (cap > 0)
                {
                    if (static_cast<size_t>(cap) > m_contact_data_scratch.size())
                        m_contact_data_scratch.resize(static_cast<size_t>(cap));

                    const int n = b2Body_GetContactData(
                        self_body, m_contact_data_scratch.data(), cap);
                    assert(n >= 0 && (size_t)n <= m_contact_data_scratch.size());

                    for (int i = 0; i < n; ++i)
                    {
                        const b2ContactData& cd = m_contact_data_scratch[i];
                        if (cd.manifold.pointCount <= 0)
                            continue;

                        // Determine which side is self.
                        const b2BodyId body_a = b2Shape_GetBody(cd.shapeIdA);
                        const bool     self_is_a = physics2d_detail::b2_body_eq(body_a, self_body);
                        const uint64_t other_body_id = physics2d_detail::b2_body_to_u64(
                            b2Shape_GetBody(self_is_a ? cd.shapeIdB : cd.shapeIdA));

                        // Normal points from A to B in Box2D convention; flip so
                        // it points from self to other.
                        const math::vec2 normal = self_is_a
                            ? math::vec2(cd.manifold.normal.x, cd.manifold.normal.y)
                            : math::vec2(-cd.manifold.normal.x, -cd.manifold.normal.y);

                        Contact& contact = writer.claim(other_body_id);
                        for (int p = 0; p < cd.manifold.pointCount; ++p)
                        {
                            const b2ManifoldPoint& mp = cd.manifold.points[p];
                            ContactPoint& out = contact.points.emplace_back();
                            out.point = math::vec2(mp.point.x, mp.point.y); // world-space
                            out.normal = normal;
                            out.normal_impulse = mp.normalImpulse;
                            out.tangent_impulse = mp.tangentImpulse;
                        }
                    }
                }
            }

            writer.finish();
        }

        // ---- Trigger overlaps ----
        // Trigger overlaps live in TriggerResult, independent of solid
        // contacts. Only the sensor shape holds the overlap list, so the
        // trigger delivers every pair to both sides; a side without the
        // component is skipped. Every TriggerResult is reset first so stale
        // overlaps do not linger.
        for (auto&& [result] : query_entity<view typesof(Physics2D::TriggerResult&)>())
            result.overlaps.clear();

        auto deliver = [](const PhysicsWorld::BodyRecord& side, uint64_t other_body_id)
        {
            if (auto* tr = side.entity.get_component<Physics2D::TriggerResult>())
            {
                for (auto& overlap : tr->overlaps)
                    if (overlap.other_body_id == other_body_id)
                        return;

                Physics2D::TriggerResult::Overlap& overlap =
                    tr->overlaps.emplace_back();
                overlap.other_body_id = other_body_id;
            }
        };

        for (auto& [_, pw_ptr] : m_worlds)
        {
            PhysicsWorld* pw = pw_ptr.get();

            for (b2BodyId trigger_body : pw->trigger_bodies)
            {
                // Bodies swept this frame are never listed.
                const auto trigger_it = pw->bodies.find(trigger_body);
                assert(trigger_it != pw->bodies.end());
                const PhysicsWorld::BodyRecord& trigger = trigger_it->second;
                const uint64_t trigger_body_id = physics2d_detail::b2_body_to_u64(trigger_body);

                auto read_overlaps = [&](b2ShapeId sensor_shape)
                {
                    if (physics2d_detail::b2_shape_eq(sensor_shape, b2_nullShapeId))
                        return;

                    const int cap = b2Shape_GetSensorCapacity(sensor_shape);
                    if (cap <= 0)
                        return;

                    if (static_cast<size_t>(cap) > m_sensor_overlap_scratch.size())
                        m_sensor_overlap_scratch.resize(static_cast<size_t>(cap));

                    const int n = b2Shape_GetSensorOverlaps(
                        sensor_shape, m_sensor_overlap_scratch.data(), cap);
                    assert(n >= 0 && (size_t)n <= m_sensor_overlap_scratch.size());

                    for (int i = 0; i < n; ++i)
                    {
                        const uint64_t visitor_body_id = physics2d_detail::b2_body_to_u64(
                            b2Shape_GetBody(m_sensor_overlap_scratch[i]));
                        if (visitor_body_id == trigger_body_id)
                            continue;

                        // Every body of the world has a record here.
                        const auto visitor_it = pw->bodies.find(b2LoadBodyId(visitor_body_id));
                        assert(visitor_it != pw->bodies.end());

                        deliver(trigger, visitor_body_id);
                        deliver(visitor_it->second, trigger_body_id);
                    }
                };

                // Collider::Mesh decomposes into compound shapes.
                read_overlaps(trigger.shape);
                for (b2ShapeId mesh_shape : trigger.mesh_shapes)
                    read_overlaps(mesh_shape);
            }
        }
    }

    void Physics2DUpdatingSystem::phase_cast_rays()
    {
        // Ray hits live in RayResult, independent of the other result
        // components. Clear every RayResult first so entities whose ray is
        // inactive (or missing) do not keep stale hits, then cast every
        // valid Collider::Ray.
        for (auto&& [result] : query_entity<view typesof(Physics2D::RayResult&)>())
            result.hits.clear();

        for (auto&& [e, result, ray, rb, trans, opos, orot,
            box, circle, capsule, mesh] :
            query_entity<view typesof(
                Physics2D::RayResult&,
                Physics2D::Collider::Ray*,
                Physics2D::Rigidbody*,
                Transform::Translation*,
                Physics2D::Offset::Position*,
                Physics2D::Offset::Rotation*,
                Physics2D::Collider::Box*,
                Physics2D::Collider::Circle*,
                Physics2D::Collider::Capsule*,
                Physics2D::Collider::Mesh*
            )>())
        {
            if (ray == nullptr || rb == nullptr || trans == nullptr)
                continue;
            // Solid colliders take priority over Ray (Ray is last in the
            // Box -> Circle -> Capsule -> Mesh -> Ray order).
            if (box || circle || capsule || mesh)
                continue;

            auto world_it = m_worlds.find(rb->layerid);
            if (world_it == m_worlds.end() || world_it->second == nullptr)
            {
                debug::logerr(
                    "Ray collider belongs to layer %zu, but the Physics2D scene config "
                    "does not define a layer with that index (declared layer count: %zu).",
                    rb->layerid, m_scene_config.layers.size());
                continue;
            }
            PhysicsWorld* pw = world_it->second.get();

            const float length = abs(ray->length);
            const math::vec2 local_dir = ray->direction.unit();
            if (length <= 0.f || (local_dir.x == 0.f && local_dir.y == 0.f))
                continue;

            math::vec2 origin;
            float       world_rot_deg;
            compute_body_pose(*trans, opos, orot, origin, world_rot_deg);

            const math::vec2 world_dir = local_dir.rotate(world_rot_deg);

            uint64_t cat = 0, msk = 0;
            physics2d_detail::compute_collision_filter(pw->groups, e, cat, msk);
            const b2QueryFilter query_filter{ cat, msk };

            ray_cast_context ctx{ pw, &result.hits, length };
            b2World_CastRay(
                pw->world,
                b2Vec2{ origin.x, origin.y },
                b2Vec2{ world_dir.x * length, world_dir.y * length },
                query_filter,
                ray_cast_callback,
                &ctx);

            // Nearest first.
            std::sort(result.hits.begin(), result.hits.end(),
                [](const Physics2D::RayResult::RayHit& a,
                    const Physics2D::RayResult::RayHit& b)
                {
                    return a.distance < b.distance;
                });
        }
    }

    void Physics2DUpdatingSystem::PhysicsUpdate()
    {
        ++m_frame;

        auto this_frame = phase_sync_worlds();
        phase_sync_bodies_in(this_frame);
        phase_step(this_frame);

        // Promote this_frame into m_worlds (drops worlds not seen this frame).
        m_worlds = std::move(this_frame);

        // Now query against the promoted m_worlds for write-back & contact collection.
        phase_sync_bodies_out();
        phase_collect_contacts();
        phase_cast_rays();
    }
}
