#define JE_IMPL
#include "jeecs/animation.hpp"
#include "jeecs/basic.hpp"
#include "jeecs/components.hpp"
#include "jeecs/core.hpp"
#include "jeecs/ecs.hpp"
#include "jeecs/file.hpp"
#include "jeecs/game.hpp"
#include "jeecs/graphic.hpp"
#include "jeecs/logging.hpp"
#include "jeecs/math.hpp"
#include "jeecs/prefix.hpp"
#include "jeecs/ray.hpp"
#include "jeecs/typing.hpp"
#include "jeecs_basic_bootup.hpp"
#include "jeecs_basic_debug.hpp"
#include "jeecs_basic_type_mgr.hpp"
#include "jeecs_core_script_system.hpp"
#include "jeecs_woolang_value.hpp"

#include "wo.h"

#include <unordered_map>
#include <optional>
#include <memory>
#include <atomic>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>

namespace jeecs::woolang_runtime::towoo {}

using namespace std;
using namespace jeecs;
using namespace jeecs::woolang_runtime::towoo;

namespace jeecs::woolang_runtime::towoo
{
    namespace
    {
        thread_local game_system* current_script_game_system_instance = nullptr;
    }

    /*
    TooWooo~
    toWoo JoyEngine generated wrap code for woolang.
    */
    struct ToWooBaseSystem : game_system
    {
        struct towoo_step_work
        {
            woort_Value m_function;

            je_type_hash_t m_work_sequence /* Single job if zero. */;

            vector<const je_type_info_t*> m_used_components;

            // 运行时收集的需求（视图需求排在最前，与 je_ecs_requirements_collect 约定一致），
            // 仅在首次查询切片缓存时用于初始化 je_collected_requirements_t。
            vector<je_component_requirement_t> m_requirements;
        };
        struct towoo_system_info
        {
            JECS_DISABLE_MOVE_AND_COPY(towoo_system_info);

            woort_CodeEnv* m_code_env;

            optional<woort_Value> m_on_enable_function;
            optional<woort_Value> m_on_disable_function;
            woort_Value m_create_function;
            woort_Value m_close_function;

            bool m_is_good;

            size_t m_registered_system_work_count;
            vector<towoo_step_work> m_preworks;
            vector<towoo_step_work> m_works;
            vector<towoo_step_work> m_lateworks;

            towoo_system_info(woort_CodeEnv* cenv)
                : m_code_env(cenv)
                , m_on_enable_function(nullopt)
                , m_on_disable_function(nullopt)
                , m_is_good(false)
                , m_registered_system_work_count(0)
            {
            }
            ~towoo_system_info()
            {
                woort_CodeEnv_drop(m_code_env);
            }
        };

        inline static shared_mutex _registered_towoo_base_systems_mx;
        inline static unordered_map<
            const je_type_info_t*, unique_ptr<towoo_system_info>>
            _registered_towoo_base_systems;

        woort_vm* m_job_vm;
        woort_value m_context;

        optional<woort_value> m_on_enable_function;
        optional<woort_value> m_on_disable_function;
        woort_value m_create_function;
        woort_value m_close_function;
        woort_value m_work_function;

        const je_type_info_t* m_type;

        vector<towoo_step_work> m_pre_dependences;
        vector<towoo_step_work> m_dependences;
        vector<towoo_step_work> m_late_dependences;

        JECS_DISABLE_MOVE_AND_COPY(ToWooBaseSystem);

        ToWooBaseSystem(game_world w, const je_type_info_t* ty)
            : game_system(w)
            , m_job_vm(nullptr)
            , m_type(ty)
        {
            shared_lock sg1(_registered_towoo_base_systems_mx);

            auto& base_info = _registered_towoo_base_systems.at(m_type);

            if (!base_info->m_is_good)
            {
                debug::logerr("System '%s' cannot create normally, "
                    "please check the corresponding script for errors.",
                    m_type->m_typename);
                return;
            }

            m_pre_dependences = base_info->m_preworks;
            m_dependences = base_info->m_works;
            m_late_dependences = base_info->m_lateworks;

            _init_job_vm(*base_info, w);
        }

        ~ToWooBaseSystem()
        {
            if (m_job_vm == nullptr)
                return;

            woort_vm* const last = woort_vm_swap(m_job_vm);
            {
                if (WOORT_VM_CALL_STATUS_NORMAL != woort_invoke(WOORT_IGNORE, m_close_function))
                {
                    debug::logerr("Failed to invoke 'close' function for system: '%s'.",
                        m_type->m_typename);
                }
            }
            (void)woort_vm_swap(last);

            _drop();
        }

        static void create_component_struct(
            woort_value writeval,
            woort_value tmpval,
            void* component,
            const je_type_info_t* ctype)
        {
            assert(component != nullptr);

            if (ctype->m_member_types != nullptr)
            {
                // 与 _generate_component_decl 一致：没有脚本解析器的成员不会出现在
                // 生成的脚本类型里，这里也必须跳过，否则后续成员的槽位下标会与
                // 脚本侧声明的字段错位（读到错误成员的数据）。
                uint16_t exposed_member_count = 0;
                for (auto* counted = ctype->m_member_types->m_members;
                    counted != nullptr;
                    counted = counted->m_next_member)
                {
                    if (typing::get_script_parser(counted->m_member_type) != nullptr)
                        ++exposed_member_count;
                }

                woort_set_struct(writeval, exposed_member_count + 1);

                uint16_t member_idx = 0;
                auto* member_tinfo = ctype->m_member_types->m_members;
                while (member_tinfo != nullptr)
                {
                    if (typing::get_script_parser(member_tinfo->m_member_type) != nullptr)
                    {
                        woort_set_pointer(tmpval,
                            static_cast<void*>(
                                static_cast<char*>(component)
                                + member_tinfo->m_member_offset));

                        woort_struct_set(writeval, member_idx + 1, tmpval);

                        ++member_idx;
                    }
                    member_tinfo = member_tinfo->m_next_member;
                }
            }
            else
            {
                woort_set_struct(writeval, 1);
            }

            woort_set_pointer(tmpval, component);
            woort_struct_set(writeval, 0, tmpval);
        }

        void _drop()
        {
            assert(m_job_vm != nullptr);
            woort_vm_close(m_job_vm);
            m_job_vm = nullptr;
        }

    private:
        void _init_job_vm(towoo_system_info& base_info, const game_world& w)
        {
            m_job_vm = woort_vm_create();
            if (m_job_vm == nullptr)
            {
                debug::logerr("Failed to create vm for system: '%s'.",
                    m_type->m_typename);
                return;
            }

            woort_vm* const last = woort_vm_swap(m_job_vm);
            {
                woort_value stack_base;
                if (!woort_push_reserve(6, &stack_base))
                {
                    debug::logerr("Failed to reserve stack for system: '%s'.",
                        m_type->m_typename);
                    woort_vm_close(m_job_vm);
                    m_job_vm = nullptr;
                }
                else
                {
                    m_context = stack_base + 0;
                    woort_set_pointer(m_context, w.handle());

                    m_create_function = stack_base + 1;
                    *woort_internal_value(m_create_function) = base_info.m_create_function;

                    m_close_function = stack_base + 2;
                    *woort_internal_value(m_close_function) = base_info.m_close_function;

                    if (base_info.m_on_enable_function.has_value())
                    {
                        *woort_internal_value(stack_base + 3) = base_info.m_on_enable_function.value();
                        m_on_enable_function.emplace(stack_base + 3);
                    }
                    if (base_info.m_on_disable_function.has_value())
                    {
                        *woort_internal_value(stack_base + 4) = base_info.m_on_disable_function.value();
                        m_on_disable_function.emplace(stack_base + 4);
                    }

                    m_work_function = stack_base + 5;

                    if (WOORT_VM_CALL_STATUS_NORMAL != woort_invoke(m_context, m_create_function))
                    {
                        debug::logerr("Failed to invoke 'create' function for system: '%s'.",
                            m_type->m_typename);
                        woort_vm_close(m_job_vm);
                        m_job_vm = nullptr;
                    }
                }
            }
            (void)woort_vm_swap(last);
        }

        void _invoke_single_work(const towoo_step_work& work, bool& aborted)
        {
            *woort_internal_value(m_work_function) = work.m_function;
            if (WOORT_VM_CALL_STATUS_NORMAL != woort_invoke(WOORT_IGNORE, m_work_function))
                aborted = true;
        }

        void _invoke_multi_work(towoo_step_work& work, bool& aborted)
        {
            je_game_world_t* const world_handle = get_world().handle();

            // 复用世界切片缓存（与原生 collection::query 路径一致）：首次查询返回 false
            // 时，用运行时收集的 je_component_requirement_t[] 初始化 je_collected_requirements_t
            // 并刷新 arch 信息；后续每帧由 _arch_modified 统一驱动更新，生命周期由世界托管。
            je_requirement_collection_t* collection = nullptr;
            if (!je_ecs_world_slice_dependence_query(
                world_handle, this, work.m_work_sequence, &collection))
            {
                collection->m_collected_requirement = je_ecs_requirements_collect(
                    work.m_requirements.data(),
                    work.m_used_components.size(),
                    work.m_requirements.size() - work.m_used_components.size());
                je_ecs_world_collection_update(world_handle, collection);
            }

            for (size_t arch_idx = 0;
                arch_idx < collection->m_cached_arch_count; ++arch_idx)
            {
                const auto& archinfo = collection->m_cached_archs[arch_idx];
                auto cur_chunk = je_arch_chunk_get(archinfo.m_arch);
                const size_t used_component_count = work.m_used_components.size();

                woort_value stack_base;
                if (!woort_push_reserve(used_component_count + 2, &stack_base))
                    break;

                woort_set_value(stack_base + 0, m_context);

                while (cur_chunk)
                {
                    auto entity_meta_addr = je_arch_entity_meta_addr_in_chunk(cur_chunk);
                    je_version_t version;
                    for (je_entity_id_in_chunk_t eid = 0;
                        eid < archinfo.m_entity_count;
                        ++eid)
                    {
                        if (JE_ENTITY_STAT_READY != entity_meta_addr[eid].m_stat)
                            continue;

                        version = entity_meta_addr[eid].m_version;

                        for (auto cmpidx = work.m_used_components.begin();
                            cmpidx != work.m_used_components.end(); ++cmpidx)
                        {
                            const size_t cmpid = cmpidx - work.m_used_components.begin();
                            const size_t unit_size = archinfo.m_view_component_size[cmpid];
                            void* component = unit_size != 0
                                ? static_cast<char*>(static_cast<void*>(cur_chunk))
                                + archinfo.m_view_component_offset[cmpid]
                                + unit_size * eid
                                : nullptr;
                            const auto* typeinfo = *cmpidx;
                            const woort_value component_st = stack_base + 2 + cmpid;

                            switch (work.m_requirements[cmpid].m_kind)
                            {
                            case JE_COMPONENT_REQUIRE_CONTAINS:
                                create_component_struct(component_st, m_work_function, component, typeinfo);
                                break;
                            case JE_COMPONENT_REQUIRE_MAYNOT:
                                if (component == nullptr)
                                    woort_set_option_none(component_st);
                                else
                                {
                                    create_component_struct(component_st, m_work_function, component, typeinfo);
                                    woort_set_option_value(component_st, component_st);
                                }
                                break;
                            case JE_COMPONENT_REQUIRE_EXCEPT:
                            default /* JE_COMPONENT_REQUIRE_ANYOF_0... */:
                                break;
                            }
                        }

                        woort_set_gchandle(
                            stack_base + 1,
                            new game_entity{ cur_chunk, eid, version },
                            WOORT_IGNORE,
                            [](void* eptr)
                            {
                                delete static_cast<game_entity*>(eptr);
                            },
                            nullptr);

                        *woort_internal_value(m_work_function) = work.m_function;
                        if (WOORT_VM_CALL_STATUS_NORMAL != woort_invoke(WOORT_IGNORE, m_work_function))
                        {
                            aborted = true;
                            return;
                        }
                    }
                    cur_chunk = je_arch_chunk_next(cur_chunk);
                }

                woort_pop(used_component_count + 2);
            }
        }

        void update_step_work(vector<towoo_step_work>& works)
        {
            current_script_game_system_instance = this;

            if (m_job_vm == nullptr)
                return;

            bool aborted = false;
            woort_vm* const last = woort_vm_swap(m_job_vm);
            {
                for (auto& work : works)
                {
                    if (work.m_work_sequence == 0)
                        _invoke_single_work(work, aborted);
                    else
                        _invoke_multi_work(work, aborted);

                    if (aborted)
                        break;
                }
            }
            (void)woort_vm_swap(last);

            if (aborted)
                _drop();

            current_script_game_system_instance = nullptr;
        }

        woort_callstatus _invoke_lifecycle(
            const optional<woort_value>& func, const char* name)
        {
            if (m_job_vm == nullptr || !func.has_value())
                return WOORT_VM_CALL_STATUS_NORMAL;

            woort_callstatus result;
            woort_vm* const last = woort_vm_swap(m_job_vm);
            {
                result = woort_invoke(WOORT_IGNORE, func.value());
            }
            (void)woort_vm_swap(last);

            if (result != WOORT_VM_CALL_STATUS_NORMAL)
            {
                debug::logerr("Failed to invoke '%s' for system: '%s'.",
                    name, m_type->m_typename);
                _drop();
            }

            return result;
        }

    public:
        void OnEnable()
        {
            _invoke_lifecycle(m_on_enable_function, "on_enable");
        }
        void OnDisable()
        {
            _invoke_lifecycle(m_on_disable_function, "on_disable");
        }
        void PreUpdate()
        {
            update_step_work(m_pre_dependences);
        }
        void Update()
        {
            update_step_work(m_dependences);
        }
        void LateUpdate()
        {
            update_step_work(m_late_dependences);
        }
    };
    struct ToWooBaseComponent
    {
        const je_type_info_t* m_type;

        ToWooBaseComponent(void*, const je_type_info_t* ty)
            : m_type(ty)
        {
            if (m_type->m_member_types == nullptr)
                return;

            auto* member = m_type->m_member_types->m_members;
            while (member != nullptr)
            {
                auto* const this_member = static_cast<void*>(
                    reinterpret_cast<char*>(this) + member->m_member_offset);

                typing::construct(member->m_member_type, this_member, nullptr);

                if (member->m_woovalue_init_may_null != nullptr)
                {
                    auto* const val = launder(
                        static_cast<PinValue*>(this_member));

                    woort_Value tmp;
                    const bool entry_tmp_gc_guard = woort_GC_sync_marking_lock();
                    {
                        woort_GCPin_get_internal_without_barrier(
                            &tmp, member->m_woovalue_init_may_null, 0);

                        woort_GCPin_set_dup_boxed_internal(
                            val->m_pin_value, 0, &tmp);
                    }
                    if (entry_tmp_gc_guard)
                        woort_GC_sync_marking_unlock();
                }

                member = member->m_next_member;
            }
        }

        ~ToWooBaseComponent()
        {
            if (m_type->m_member_types == nullptr)
                return;

            auto* member = m_type->m_member_types->m_members;
            while (member != nullptr)
            {
                auto* this_member = static_cast<void*>(
                    reinterpret_cast<char*>(this) + member->m_member_offset);
                typing::destruct(member->m_member_type, this_member);
                member = member->m_next_member;
            }
        }

        ToWooBaseComponent(const ToWooBaseComponent& another)
            : m_type(another.m_type)
        {
            if (m_type->m_member_types == nullptr)
                return;

            auto* member = m_type->m_member_types->m_members;
            while (member != nullptr)
            {
                auto* this_member = static_cast<void*>(
                    reinterpret_cast<char*>(this) + member->m_member_offset);
                auto* other_member = static_cast<const void*>(
                    reinterpret_cast<const char*>(&another) + member->m_member_offset);

                typing::copy(member->m_member_type, this_member, other_member);
                member = member->m_next_member;
            }
        }

        ToWooBaseComponent(ToWooBaseComponent&& another)
            : m_type(another.m_type)
        {
            if (m_type->m_member_types == nullptr)
                return;

            auto* member = m_type->m_member_types->m_members;
            while (member != nullptr)
            {
                auto* this_member = static_cast<void*>(
                    reinterpret_cast<char*>(this) + member->m_member_offset);
                auto* other_member = static_cast<void*>(
                    reinterpret_cast<char*>(&another) + member->m_member_offset);

                typing::move(member->m_member_type, this_member, other_member);
                member = member->m_next_member;
            }
        }
    };

    namespace
    {
        enum class _jetowoo_job_type
        {
            PRE_UPDATE,
            UPDATE,
            LATE_UPDATE,
        };

        // ==========================================================================
        // File-scope helpers and WOORT_API / free functions (global scope)
        // ==========================================================================

        //
        // Helpers for je_towoo_api_update
        //

        vector<const je_type_info_t*> _gather_all_registed_types()
        {
            return debug::get_all_registered_types();
        }

        // 脚本类型名 -> 拥有该脚本类型的 C++ 类型（按注册顺序）。
        // 脚本类型名通常只对应一个 C++ 类型；但泛型脚本类型（如 file_resource<T>，
        // 所有 T 的 JEScriptTypeName 都是 "file_resource"）会对应多个 C++ 类型，
        // 它们各有自己的解析器，仅凭脚本类型名无法区分。
        using _script_type_binders_t = vector<pair<
            const je_typeinfo_script_parser_t*, vector<const je_type_info_t*>>>;

        _script_type_binders_t _collect_script_type_binders(
            const vector<const je_type_info_t*>& all_registed_types)
        {
            _script_type_binders_t binders;

            for (auto* typeinfo : all_registed_types)
            {
                if (typeinfo == nullptr)
                    continue;

                auto* script_parser_info = typing::get_script_parser(typeinfo);
                if (script_parser_info == nullptr)
                    continue;

                auto fnd = find_if(binders.begin(), binders.end(),
                    [script_parser_info](const auto& binder)
                    {
                        return strcmp(binder.first->m_woolang_typename,
                            script_parser_info->m_woolang_typename) == 0;
                    });

                if (fnd == binders.end())
                    binders.emplace_back(script_parser_info, vector{ typeinfo });
                else
                    fnd->second.push_back(typeinfo);
            }

            return binders;
        }

        // 把 C++ 类型名编码成合法的 Woolang 标识符：字母、数字原样保留，其余字符
        //（包括 '_'）写成 '_' 加两位十六进制，保证不同的 C++ 类型名不会编码成同一个标识符。
        string _encode_cpp_typename(const char* cpp_typename)
        {
            string ident;

            for (const auto* p = (const unsigned char*)cpp_typename; *p != '\0'; ++p)
            {
                if ((*p >= 'a' && *p <= 'z') || (*p >= 'A' && *p <= 'Z') || (*p >= '0' && *p <= '9'))
                    ident += (char)*p;
                else
                {
                    ident += '_';
                    ident += (char)("0123456789abcdef"[*p >> 4]);
                    ident += (char)("0123456789abcdef"[*p & 0xF]);
                }
            }

            return ident;
        }

        // 成员应绑定的解析器 meta。脚本类型名只对应一个 C++ 类型时是 X::meta；
        // 对应多个 C++ 类型时必须是成员自己那个 C++ 类型的 X::parser_<编码后的 C++ 类型名>，
        // 否则 je::typeinfo::load("X") 只会解析到其中最先注册的那个（如把 Audio::Source::buffer
        // 的 file_resource<audio::buffer> 当成 file_resource<font> 去加载）。
        string _member_parser_meta(
            const _script_type_binders_t& binders,
            const je_type_info_t* member_type)
        {
            auto* parser = typing::get_script_parser(member_type);
            assert(parser != nullptr);

            auto fnd = find_if(binders.begin(), binders.end(),
                [parser](const auto& binder)
                {
                    return strcmp(binder.first->m_woolang_typename, parser->m_woolang_typename) == 0;
                });
            assert(fnd != binders.end());

            if (fnd->second.size() == 1)
                return string(parser->m_woolang_typename) + "::meta";

            return string(parser->m_woolang_typename) + "::parser_"
                + _encode_cpp_typename(member_type->m_typename);
        }

        string _generate_type_decl(const _script_type_binders_t& binders)
        {
            string type_decl =
                R"(// This file is auto-generated by JoyEngineECS.
// Do not edit this file manually.
import pkg::std;

import je;
import je::audio;
import je::ecs;
import je::graphic;
import je::input;
import je::typeinfo;
)";

            for (const auto& [script_parser_info, cpp_types] : binders)
            {
                type_decl +=
                    string("// Declear of '") + script_parser_info->m_woolang_typename + "'\n"
                    + script_parser_info->m_woolang_typedecl + "\n"
                    "namespace "
                    + script_parser_info->m_woolang_typename + "\n{\n"
                    "    pub type meta: void\n    {\n"
                    "        pub let typeinfo = je::typeinfo::load(\""
                    + script_parser_info->m_woolang_typename + "\")->unwrap;\n"
                    "    }\n";

                if (cpp_types.size() > 1)
                {
                    type_decl +=
                        "\n"
                        "    // This script type is shared by several C++ types, each with its own\n"
                        "    // parser. Members bind to X::parser_<encoded C++ type name> instead;\n"
                        "    // X::meta::typeinfo resolves to the first registered C++ type.\n";

                    for (const auto* cpp_type : cpp_types)
                    {
                        type_decl +=
                            string("    // C++ type: ") + cpp_type->m_typename + "\n"
                            "    pub type parser_" + _encode_cpp_typename(cpp_type->m_typename) + ": void\n"
                            "    {\n"
                            "        pub let typeinfo = je::typeinfo::load(\""
                            + cpp_type->m_typename + "\")->unwrap;\n"
                            "    }\n";
                    }
                }

                type_decl += "}\n\n";
            }

            return type_decl;
        }

        string _generate_component_decl(
            const vector<const je_type_info_t*>& all_registed_types,
            const _script_type_binders_t& binders)
        {
            string component_decl =
                R"(// This file is auto-generated by JoyEngineECS.
// Do not edit this file manually.
import pkg::std;

import je;
import je::audio;
import je::ecs;
import je::graphic;
import je::input;
import je::typeinfo;
import je::towoo;
import je::towoo::types;
)";

            for (auto* typeinfo : all_registed_types)
            {
                if (typeinfo == nullptr)
                    continue;

                if (typeinfo->m_type_class != je_typing_class_t::JE_COMPONENT)
                    continue;

                string tname = typeinfo->m_typename;
                if (tname.empty())
                {
                    debug::logerr("Component type %p have an empty name, pleace check.", typeinfo);
                    continue;
                }

                const size_t index = tname.find_last_of(':');
                optional<string> tnamespace = nullopt;
                if (index < tname.size() - 1 && index >= 1)
                {
                    tnamespace = optional(tname.substr(0, index - 1));
                    tname = tname.substr(index + 1);
                }

                component_decl += string("// Declear of '") + typeinfo->m_typename + "'\n";
                if (tnamespace)
                    component_decl += "namespace " + tnamespace.value() + "{\n";

                component_decl += "pub type " + tname + ": struct{\n    pub __addr: handle,\n";

                if (typeinfo->m_member_types != nullptr)
                {
                    auto* registed_member = typeinfo->m_member_types->m_members;
                    while (registed_member != nullptr)
                    {
                        auto* parser = typing::get_script_parser(registed_member->m_member_type);
                        if (parser != nullptr)
                        {
                            const char* real_type_name =
                                registed_member->m_woovalue_type_may_null == nullptr
                                ? parser->m_woolang_typename
                                : registed_member->m_woovalue_type_may_null;

                            component_decl +=
                                string("    pub ") + registed_member->m_member_name
                                + ": je::towoo::member<" + real_type_name + ", "
                                + _member_parser_meta(binders, registed_member->m_member_type) + ">,\n";
                        }
                        registed_member = registed_member->m_next_member;
                    }
                }
                component_decl += "}\n{\n";

                component_decl += string(
                    "    pub type meta: void\n"
                    "    {\n"
                    "        pub let typeinfo = je::typeinfo::load(\"")
                    + typeinfo->m_typename + "\")->unwrap;\n"
                    "    }\n";

                component_decl += "}\n";

                if (tnamespace)
                    component_decl += "}\n";
                component_decl += "\n";
            }

            return component_decl;
        }

#ifndef NDEBUG
#if JE4_CURRENT_PLATFORM == JE4_PLATFORM_WINDOWS \
    || JE4_CURRENT_PLATFORM == JE4_PLATFORM_LINUX \
    || JE4_CURRENT_PLATFORM == JE4_PLATFORM_MACOS
        // Debug builds on desktop platforms also dump the generated decl files into
        // the project directory, so editors/IDEs can inspect and complete them.
        // The 'je/towoo' directory is guaranteed to exist by the project.
        void _dump_towoo_decl_to_project(
            const char* filename, const string& file_content)
        {
            vector<char> file_loc;
            file_loc.resize(woort_get_file_loc(__FILE__, nullptr, 0) + 1);
            (void)woort_get_file_loc(__FILE__, file_loc.data(), file_loc.size());

            const string dump_file = string(file_loc.data()) + "/../je/towoo/" + filename;

            if (FILE* file = fopen(dump_file.c_str(), "wb"))
            {
                fwrite(file_content.data(), sizeof(char), file_content.size(), file);
                fclose(file);
            }
            else
            {
                debug::logwarn(
                    "Unable to dump '%s' to project directory, please check.",
                    dump_file.c_str());
            }
        }
#endif
#endif

        //
        // Helpers for je_towoo_system_register
        //

        bool _load_system_functions(
            woort_CodeEnv* cenv,
            woort_value initfunc,
            woort_value create_function,
            woort_value close_function,
            woort_value on_enable_function,
            woort_value on_disable_function,
            const char* system_name,
            const char* script_path)
        {
            if (!woort_load_extern_const(initfunc, cenv, "_init_towoo_system"))
            {
                debug::logerr(
                    "Failed to register: '%s' cannot find '_init_towoo_system' in '%s', "
                    "forget to import je/towoo/system.wo ?",
                    system_name, script_path);
                return false;
            }
            if (!woort_load_extern_const(create_function, cenv, "create"))
            {
                debug::logerr(
                    "Failed to register: '%s' cannot find 'create' function in '%s'.",
                    system_name, script_path);
                return false;
            }
            if (!woort_load_extern_const(close_function, cenv, "close"))
            {
                debug::logerr(
                    "Failed to register: '%s' cannot find 'close' in '%s'.",
                    system_name, script_path);
                return false;
            }
            return true;
        }

        bool _boot_and_extract_functions(
            woort_vm* vmm,
            woort_CodeEnv* cenv,
            woort_value create_function,
            woort_value close_function,
            woort_value on_enable_function,
            woort_value on_disable_function,
            ToWooBaseSystem::towoo_system_info* sysinfo_ptr,
            const char* system_name)
        {
            if (WOORT_VM_CALL_STATUS_NORMAL != woort_bootup(WOORT_IGNORE, cenv, true))
            {
                debug::logerr("Failed to register: '%s', init failed: '%s'.",
                    system_name, woort_vm_get_runtime_error(vmm));
                return false;
            }

            sysinfo_ptr->m_create_function = *woort_internal_value(create_function);
            sysinfo_ptr->m_close_function = *woort_internal_value(close_function);

            if (woort_load_extern_const(on_enable_function, cenv, "on_enable"))
                sysinfo_ptr->m_on_enable_function.emplace() = *woort_internal_value(on_enable_function);

            if (woort_load_extern_const(on_disable_function, cenv, "on_disable"))
                sysinfo_ptr->m_on_disable_function.emplace() = *woort_internal_value(on_disable_function);

            return true;
        }

        const je_type_info_t* _register_system_type(const char* system_name)
        {
            je_towoo_system_unregister(je_typing_info_get_by_name(system_name));

            const je_type_info_t* created_system_type_info = je_typing_register(
                system_name,
                basic::hash_compile_time(system_name),
                sizeof(ToWooBaseSystem),
                alignof(ToWooBaseSystem),
                je_typing_class_t::JE_SYSTEM,
                typing::default_functions<ToWooBaseSystem>::constructor,
                typing::default_functions<ToWooBaseSystem>::destructor,
                typing::default_functions<ToWooBaseSystem>::copier,
                typing::default_functions<ToWooBaseSystem>::mover);

            je_typing_system_updater_register(
                created_system_type_info,
                typing::default_functions<ToWooBaseSystem>::on_enable,
                typing::default_functions<ToWooBaseSystem>::on_disable,
                typing::default_functions<ToWooBaseSystem>::pre_update,
                typing::default_functions<ToWooBaseSystem>::state_update,
                typing::default_functions<ToWooBaseSystem>::update,
                typing::default_functions<ToWooBaseSystem>::physics_update,
                typing::default_functions<ToWooBaseSystem>::transform_update,
                typing::default_functions<ToWooBaseSystem>::late_update,
                typing::default_functions<ToWooBaseSystem>::commit_update,
                typing::default_functions<ToWooBaseSystem>::graphic_update);

            return created_system_type_info;
        }

        void _init_system_with_vm(
            woort_vm* vmm,
            const je_type_info_t* created_system_type_info,
            ToWooBaseSystem::towoo_system_info* sysinfo_ptr,
            woort_value initfunc,
            woort_value stack_base,
            const char* system_name)
        {
            woort_set_pointer(stack_base + 0,
                const_cast<je_type_info_t*>(created_system_type_info));

            if (WOORT_VM_CALL_STATUS_NORMAL != woort_invoke(WOORT_IGNORE, initfunc))
            {
                debug::logerr(
                    "Failed to register: '%s', '_init_towoo_system' failed: '%s'.",
                    system_name, woort_vm_get_runtime_error(vmm));
            }
            else
            {
                sysinfo_ptr->m_is_good = true;
            }
        }

        //
        // Helpers for wojeapi_towoo_update_component_data
        //

        struct _wooval_type
        {
            string m_wooval_type;
            woort_Value m_wooval_val;
        };
        struct _member_info
        {
            string m_name;
            optional<_wooval_type> m_wooval_type;
            const je_type_info_t* m_type;
            size_t m_offset;
        };

        pair<vector<_member_info>, pair<size_t, size_t>>
            _parse_member_defs(woort_value members)
        {
            const size_t member_count = woort_vec_len(members);

            size_t component_size = sizeof(ToWooBaseComponent);
            size_t component_align = alignof(ToWooBaseComponent);
            vector<_member_info> member_defs;

            woort_value stack_base;
            if (!woort_push_reserve(3, &stack_base))
            {
                woort_panic(WOORT_PANIC_STACK_OVERFLOW, "Stack overflow.");
                return { {}, { component_size, component_align } };
            }

            const woort_value member_def = stack_base + 0;
            const woort_value je_member_info_t = stack_base + 1;
            const woort_value wooval_init = stack_base + 2;

            for (size_t i = 0; i < member_count; ++i)
            {
                (void)woort_vec_get(member_def, members, i);

                woort_struct_get(je_member_info_t, member_def, 0);
                const string member_name = woort_string(je_member_info_t);

                woort_struct_get(je_member_info_t, member_def, 1);
                auto* member_typeinfo =
                    static_cast<const je_type_info_t*>(woort_pointer(je_member_info_t));

                optional<_wooval_type> member_wooval_type = nullopt;
                woort_struct_get(je_member_info_t, member_def, 2);
                if (woort_option_get(je_member_info_t, je_member_info_t))
                {
                    woort_struct_get(je_member_info_t, je_member_info_t, 0);
                    woort_struct_get(wooval_init, je_member_info_t, 1);

                    _wooval_type wt{ woort_string(je_member_info_t) };
                    wt.m_wooval_val = *woort_internal_value(wooval_init);

                    member_wooval_type = optional(wt);
                }

                component_size = basic::allign_size(component_size, member_typeinfo->m_align);
                member_defs.push_back(_member_info{
                    member_name, member_wooval_type, member_typeinfo, component_size });

                component_size += member_typeinfo->m_size;
                component_align = max(component_align, member_typeinfo->m_align);
            }
            // Update size by align.
            component_size = basic::allign_size(component_size, component_align);

            return { member_defs, { component_size, component_align } };
        }

        void _register_component_members(
            const je_type_info_t* towoo_component_tinfo,
            const vector<_member_info>& member_defs)
        {
            woort_value wooval_init;
            if (!woort_push_reserve(1, &wooval_init))
            {
                woort_panic(WOORT_PANIC_STACK_OVERFLOW, "Stack overflow.");
                return;
            }

            for (auto& memberinfo : member_defs)
            {
                const _wooval_type* wooval = memberinfo.m_wooval_type.has_value()
                    ? &memberinfo.m_wooval_type.value()
                    : nullptr;

                if (wooval != nullptr)
                    *woort_internal_value(wooval_init) = wooval->m_wooval_val;

                je_typing_member_register(
                    towoo_component_tinfo,
                    memberinfo.m_type,
                    memberinfo.m_name.c_str(),
                    wooval != nullptr ? wooval->m_wooval_type.c_str() : nullptr,
                    wooval != nullptr ? wooval_init : WOORT_IGNORE,
                    memberinfo.m_offset);
            }
        }

    }

    void bootup(int, char**)
    {
    }
    void shutdown()
    {
        lock_guard g1(ToWooBaseSystem::_registered_towoo_base_systems_mx);
        ToWooBaseSystem::_registered_towoo_base_systems.clear();
    }
}

void je_towoo_system_unregister(/* OPTIONAL */ const je_type_info_t* tinfo)
{
    if (tinfo == nullptr)
        return;

    lock_guard g1(ToWooBaseSystem::_registered_towoo_base_systems_mx);
    auto registered_system_fnd =
        ToWooBaseSystem::_registered_towoo_base_systems.find(tinfo);
    if (registered_system_fnd
        == ToWooBaseSystem::_registered_towoo_base_systems.end())
    {
        debug::logerr(
            "There is no towoo-system of type '%p', failed to unregister.", tinfo);
    }
    else
    {
        ToWooBaseSystem::_registered_towoo_base_systems.erase(
            registered_system_fnd);
        je_typing_unregister(tinfo);
    }
}

// ==========================================================================
// WOORT_API wrappers for component operations
// ==========================================================================

WOORT_API woort_api wojeapi_towoo_add_component(void)
{
    auto* e = static_cast<je_game_entity_t*>(woort_gcpointer(0));
    auto* ty = static_cast<const je_type_info_t*>(woort_pointer(1));

    void* comp = je_ecs_world_entity_component_add(e, ty->m_id);

    woort_value stack_base;
    if (!woort_push_reserve(1, &stack_base))
        return woort_ret_panic("Stack overflow.");

    ToWooBaseSystem::create_component_struct(
        WOORT_RETURN_SLOT, stack_base, comp, ty);
    return woort_ret_value(WOORT_RETURN_SLOT);
}
WOORT_API woort_api wojeapi_towoo_get_component(void)
{
    auto* e = static_cast<je_game_entity_t*>(woort_gcpointer(0));
    auto* ty = static_cast<const je_type_info_t*>(woort_pointer(1));

    void* comp = je_ecs_world_entity_component_get(e, ty->m_id);
    if (comp != nullptr)
    {
        woort_value stack_base;
        if (!woort_push_reserve(1, &stack_base))
            return woort_ret_panic("Stack overflow.");

        ToWooBaseSystem::create_component_struct(
            WOORT_RETURN_SLOT, stack_base, comp, ty);
        return woort_ret_option_value(WOORT_RETURN_SLOT);
    }
    return woort_ret_option_none();
}
WOORT_API woort_api wojeapi_towoo_remove_component(void)
{
    auto* e = static_cast<je_game_entity_t*>(woort_gcpointer(0));
    auto* ty = static_cast<const je_type_info_t*>(woort_pointer(1));

    je_ecs_world_entity_component_remove(e, ty->m_id);
    return woort_ret_void();
}
WOORT_API woort_api wojeapi_towoo_member_get(void)
{
    auto* ty = static_cast<const je_type_info_t*>(woort_pointer(0));

    assert(typing::get_script_parser(ty) != nullptr);
    typing::get_script_parser(ty)->m_script_parse_c2w(woort_pointer(1), WOORT_RETURN_SLOT);

    return woort_ret();
}
WOORT_API woort_api wojeapi_towoo_member_set(void)
{
    auto* ty = static_cast<const je_type_info_t*>(woort_pointer(0));

    assert(typing::get_script_parser(ty) != nullptr);
    typing::get_script_parser(ty)->m_script_parse_w2c(woort_pointer(1), 2);

    return woort_ret_void();
}

// ==========================================================================
// System registration / lifecycle
// ==========================================================================

void je_towoo_api_update()
{
    // ATTENTION: woolang_parsing_type_decl cannot import je/towoo/components in any way,
    // because towoo components depend on this file being loaded, and during packaging,
    // components are already loaded; this would cause circular dependency, where the
    // typeinfo lookup fails because the dependency isn't yet loaded.
    const auto all_registed_types = _gather_all_registed_types();
    const auto script_type_binders = _collect_script_type_binders(all_registed_types);

    const string woolang_parsing_type_decl =
        _generate_type_decl(script_type_binders);
    const string woolang_component_type_decl =
        _generate_component_decl(all_registed_types, script_type_binders);

    if (!woort_vfs_create(
        "je/towoo/types.wo",
        woolang_parsing_type_decl.c_str(),
        woolang_parsing_type_decl.size(),
        true))
    {
        debug::logfatal("Unable to regenerate 'je/towoo/types.wo' please check.");
    }
    if (!woort_vfs_create(
        "je/towoo/components.wo",
        woolang_component_type_decl.c_str(),
        woolang_component_type_decl.size(),
        true))
    {
        debug::logfatal("Unable to regenerate 'je/towoo/components.wo' please check.");
    }

#ifndef NDEBUG
#if JE4_CURRENT_PLATFORM == JE4_PLATFORM_WINDOWS \
    || JE4_CURRENT_PLATFORM == JE4_PLATFORM_LINUX \
    || JE4_CURRENT_PLATFORM == JE4_PLATFORM_MACOS
    _dump_towoo_decl_to_project("types.wo", woolang_parsing_type_decl);
    _dump_towoo_decl_to_project("components.wo", woolang_component_type_decl);
#endif
#endif
}

/* OPTIONAL: If registration failed */ const je_type_info_t* je_towoo_system_register(
    const char* system_name,
    const char* script_path)
{
    const je_type_info_t* created_system_type_info = nullptr;

    je_file_t* texfile = je_file_open(script_path);
    if (texfile == nullptr)
    {
        debug::logerr("Failed to register: '%s' unable to open file '%s'.",
            system_name, script_path);
        return nullptr;
    }

    const size_t script_size = je_file_size(texfile);
    char* src = static_cast<char*>(malloc(script_size + 1));
    je_file_read(src, sizeof(char), script_size, texfile);
    src[script_size] = 0;

    wo_CompileErrors* cerror;
    woort_CodeEnv* cenv = wo_load_binary(script_path, src, script_size, &cerror);

    je_file_close(texfile);
    free(src);

    if (cenv == nullptr)
    {
        debug::logerr("Failed to register: '%s' failed to compile:\n%s",
            system_name, wo_get_compile_error(cerror, WO_PLAIM));
        wo_compile_errors_free(cerror);
        return nullptr;
    }

    auto systinfo =
        make_unique<ToWooBaseSystem::towoo_system_info>(cenv);
    auto* sysinfo_ptr = systinfo.get();

    woort_vm* const vmm = woort_vm_create();
    if (vmm == nullptr)
    {
        debug::logerr("Failed to register: '%s': Create VM failed.", system_name);
        return nullptr;
    }

    woort_vm* const last = woort_vm_swap(vmm);
    {
        woort_value stack_base;
        if (!woort_push_reserve(6, &stack_base))
        {
            debug::logerr("Failed to register: '%s': Stack overflow.", system_name);
        }
        else
        {
            const woort_value initfunc = stack_base + 1;
            const woort_value create_function = stack_base + 2;
            const woort_value close_function = stack_base + 3;
            const woort_value on_enable_function = stack_base + 4;
            const woort_value on_disable_function = stack_base + 5;

            if (_load_system_functions(cenv, initfunc, create_function, close_function,
                on_enable_function, on_disable_function, system_name, script_path)
                && _boot_and_extract_functions(vmm, cenv, create_function, close_function,
                    on_enable_function, on_disable_function, sysinfo_ptr, system_name))
            {
                created_system_type_info = _register_system_type(system_name);

                assert(ToWooBaseSystem::_registered_towoo_base_systems.find(
                    created_system_type_info)
                    == ToWooBaseSystem::_registered_towoo_base_systems.end());

                {
                    lock_guard ug1(
                        ToWooBaseSystem::_registered_towoo_base_systems_mx);
                    ToWooBaseSystem::_registered_towoo_base_systems
                        [created_system_type_info] = std::move(systinfo);
                }

                _init_system_with_vm(vmm, created_system_type_info,
                    sysinfo_ptr, initfunc, stack_base, system_name);
            }
            woort_pop(6);
        }
    }
    (void)woort_vm_swap(last);
    woort_vm_close(vmm);

    return created_system_type_info;
}

// ==========================================================================
// System job registration
// ==========================================================================

WOORT_API woort_api wojeapi_towoo_register_system_job(void)
{
    lock_guard g1(ToWooBaseSystem::_registered_towoo_base_systems_mx);

    auto* tinfo = static_cast<const je_type_info_t*>(woort_pointer(0));
    auto registered_system_fnd =
        ToWooBaseSystem::_registered_towoo_base_systems.find(tinfo);
    if (registered_system_fnd
        == ToWooBaseSystem::_registered_towoo_base_systems.end())
    {
        debug::logerr("The towoo-system type: '%p' has not been registered.", tinfo);
        return woort_ret_void();
    }

    auto& works = registered_system_fnd->second;

    ToWooBaseSystem::towoo_step_work stepwork;
    stepwork.m_function = *woort_internal_value(1);

    const _jetowoo_job_type que = static_cast<_jetowoo_job_type>(woort_int(2));
    const woort_value requirements = 3;
    const size_t component_arg_count = static_cast<size_t>(woort_int(4));
    const bool is_single_work = woort_bool(5);

    woort_value stack_base;
    if (!woort_push_reserve(2, &stack_base))
        return woort_ret_panic("Stack overflow.");

    const woort_value requirement_info = stack_base + 0;
    const woort_value elem = stack_base + 1;

    if (!is_single_work)
    {
        stepwork.m_work_sequence = ++works->m_registered_system_work_count;

        const size_t requirements_count = woort_vec_len(requirements);
        for (size_t i = 0; i < requirements_count; ++i)
        {
            (void)woort_vec_get(requirement_info, requirements, i);

            woort_struct_get(elem, requirement_info, 2);
            const auto* typeinfo =
                static_cast<const je_type_info_t*>(woort_pointer(elem));

            woort_struct_get(elem, requirement_info, 0);
            const je_component_requirement_kind_t ty =
                static_cast<je_component_requirement_kind_t>(woort_int(elem));

            woort_struct_get(elem, requirement_info, 1);

            const int req_kind =
                ty >= JE_COMPONENT_REQUIRE_ANYOF_0
                ? ty + static_cast<int>(woort_int(elem))
                : ty;

            stepwork.m_requirements.push_back(
                je_component_requirement_t{ req_kind, typeinfo->m_id });

            if (i < component_arg_count)
                stepwork.m_used_components.push_back(typeinfo);
        }
    }
    else
        stepwork.m_work_sequence = 0;

    switch (que)
    {
    case _jetowoo_job_type::PRE_UPDATE:
        works->m_preworks.push_back(stepwork);
        break;
    case _jetowoo_job_type::UPDATE:
        works->m_works.push_back(stepwork);
        break;
    case _jetowoo_job_type::LATE_UPDATE:
        works->m_lateworks.push_back(stepwork);
        break;
    }

    return woort_ret_void();
}

// ==========================================================================
// Dynamic component type registration
// ==========================================================================

WOORT_API woort_api wojeapi_towoo_update_component_data(void)
{
    const string component_name = woort_string(0);

    auto* towoo_component_tinfo = je_typing_info_get_by_name(component_name.c_str());
    if (towoo_component_tinfo != nullptr)
    {
        if (towoo_component_tinfo->m_hash
            != basic::hash_compile_time(
                ("_towoo_component_" + component_name).c_str()))
            return woort_ret_panic(
                "Invalid towoo component name, cannot same as native-components.");
    }

    const woort_value members = 1;

    auto [member_defs, size_align] = _parse_member_defs(members);
    const size_t component_size = size_align.first;
    const size_t component_align = size_align.second;

    if (towoo_component_tinfo == nullptr)
    {
        towoo_component_tinfo = je_typing_register(
            component_name.c_str(),
            basic::hash_compile_time(
                ("_towoo_component_" + component_name).c_str()),
            component_size,
            component_align,
            je_typing_class_t::JE_COMPONENT,
            typing::default_functions<ToWooBaseComponent>::constructor,
            typing::default_functions<ToWooBaseComponent>::destructor,
            typing::default_functions<ToWooBaseComponent>::copier,
            typing::default_functions<ToWooBaseComponent>::mover);
    }
    else
    {
        typing::reset_type(
            towoo_component_tinfo,
            component_size,
            component_align,
            typing::default_functions<ToWooBaseComponent>::constructor,
            typing::default_functions<ToWooBaseComponent>::destructor,
            typing::default_functions<ToWooBaseComponent>::copier,
            typing::default_functions<ToWooBaseComponent>::mover);
    }

    _register_component_members(towoo_component_tinfo, member_defs);

    return woort_ret_pointer(
        const_cast<je_type_info_t*>(towoo_component_tinfo));
}

// ==========================================================================
// Math conversion functions
// ==========================================================================

math::vec2 wo_vec2(woort_value val)
{
    math::vec2 result;
    result.x = woort_struct_get_float(val, 0);
    result.y = woort_struct_get_float(val, 1);
    return result;
}
math::vec3 wo_vec3(woort_value val)
{
    math::vec3 result;
    result.x = woort_struct_get_float(val, 0);
    result.y = woort_struct_get_float(val, 1);
    result.z = woort_struct_get_float(val, 2);
    return result;
}
math::vec4 wo_vec4(woort_value val)
{
    math::vec4 result;
    result.x = woort_struct_get_float(val, 0);
    result.y = woort_struct_get_float(val, 1);
    result.z = woort_struct_get_float(val, 2);
    result.w = woort_struct_get_float(val, 3);
    return result;
}
math::quat wo_quat(woort_value val)
{
    math::quat result;
    result.x = woort_struct_get_float(val, 0);
    result.y = woort_struct_get_float(val, 1);
    result.z = woort_struct_get_float(val, 2);
    result.w = woort_struct_get_float(val, 3);
    return result;
}

void wo_set_vec2(woort_value target, const math::vec2& v)
{
    woort_set_struct(target, 2);
    woort_struct_set_float(target, 0, v.x);
    woort_struct_set_float(target, 1, v.y);
}
void wo_set_vec3(woort_value target, const math::vec3& v)
{
    woort_set_struct(target, 3);
    woort_struct_set_float(target, 0, v.x);
    woort_struct_set_float(target, 1, v.y);
    woort_struct_set_float(target, 2, v.z);
}
void wo_set_vec4(woort_value target, const math::vec4& v)
{
    woort_set_struct(target, 4);
    woort_struct_set_float(target, 0, v.x);
    woort_struct_set_float(target, 1, v.y);
    woort_struct_set_float(target, 2, v.z);
    woort_struct_set_float(target, 3, v.w);
}
void wo_set_quat(woort_value target, const math::quat& v)
{
    woort_set_struct(target, 4);
    woort_struct_set_float(target, 0, v.x);
    woort_struct_set_float(target, 1, v.y);
    woort_struct_set_float(target, 2, v.z);
    woort_struct_set_float(target, 3, v.w);
}
void wo_mat4(float* out_mat, woort_value val)
{
    for (size_t i = 0; i < 16; ++i)
        out_mat[i] = woort_struct_get_float(val, i);
}
void wo_set_mat4(woort_value target, const float* mat)
{
    woort_set_struct(target, 16);
    for (size_t i = 0; i < 16; ++i)
        woort_struct_set_float(target, i, mat[i]);
}

template <typename T>
T& wo_component(woort_value val, woort_value tmp)
{
    woort_struct_get(tmp, val, 0);
    return *static_cast<T*>(woort_pointer(tmp));
}

template <typename T>
T* wo_option_component(woort_value val, woort_value tmp)
{
    if (woort_option_get(tmp, val))
    {
        woort_struct_get(tmp, tmp, 0);
        return static_cast<T*>(woort_pointer(tmp));
    }
    return nullptr;
}

// ==========================================================================
// Native API wrappers
// ==========================================================================

WOORT_API woort_api wojeapi_towoo_ray_create(void)
{
    return woort_ret_gchandle(
        new math::ray(wo_vec3(0), wo_vec3(1)),
        WOORT_IGNORE,
        [](void* p) { delete static_cast<math::ray*>(p); },
        nullptr);
}
WOORT_API woort_api wojeapi_towoo_ray_from_camera(void)
{
    return woort_ret_gchandle(
        new math::ray(
            wo_component<Transform::Translation>(0, WOORT_RETURN_SLOT),
            wo_component<Camera::Projection>(1, WOORT_RETURN_SLOT),
            wo_vec2(2),
            woort_bool(3)),
        WOORT_IGNORE,
        [](void* p) { delete static_cast<math::ray*>(p); },
        nullptr);
}
WOORT_API woort_api wojeapi_towoo_ray_intersect_entity(void)
{
    auto* ray = static_cast<math::ray*>(woort_gcpointer(0));
    auto result = ray->intersect_entity(
        wo_component<Transform::Translation>(1, WOORT_RETURN_SLOT),
        wo_option_component<Renderer::Shape>(2, WOORT_RETURN_SLOT),
        woort_bool(3));

    if (result.intersected)
    {
        wo_set_vec3(WOORT_RETURN_SLOT, result.place);
        return woort_ret_option_value(WOORT_RETURN_SLOT);
    }
    return woort_ret_option_none();
}
WOORT_API woort_api wojeapi_towoo_ray_origin(void)
{
    auto* ray = static_cast<math::ray*>(woort_gcpointer(0));
    wo_set_vec3(WOORT_RETURN_SLOT, ray->orgin);
    return woort_ret();
}
WOORT_API woort_api wojeapi_towoo_ray_direction(void)
{
    auto* ray = static_cast<math::ray*>(woort_gcpointer(0));
    wo_set_vec3(WOORT_RETURN_SLOT, ray->direction);
    return woort_ret();
}

WOORT_API woort_api wojeapi_towoo_math_sqrt(void)
{
    return woort_ret_real(sqrt(woort_real(0)));
}
WOORT_API woort_api wojeapi_towoo_math_sin(void)
{
    return woort_ret_real(sin(woort_real(0)));
}
WOORT_API woort_api wojeapi_towoo_math_cos(void)
{
    return woort_ret_real(cos(woort_real(0)));
}
WOORT_API woort_api wojeapi_towoo_math_tan(void)
{
    return woort_ret_real(tan(woort_real(0)));
}
WOORT_API woort_api wojeapi_towoo_math_asin(void)
{
    return woort_ret_real(asin(woort_real(0)));
}
WOORT_API woort_api wojeapi_towoo_math_acos(void)
{
    return woort_ret_real(acos(woort_real(0)));
}
WOORT_API woort_api wojeapi_towoo_math_atan(void)
{
    return woort_ret_real(atan(woort_real(0)));
}
WOORT_API woort_api wojeapi_towoo_math_atan2(void)
{
    return woort_ret_real(atan2(woort_real(0), woort_real(1)));
}
WOORT_API woort_api wojeapi_color_to_srgb(void)
{
    const auto linear = wo_vec4(0);
    wo_set_vec4(
        WOORT_RETURN_SLOT,
        math::color(linear.x, linear.y, linear.z, linear.w).to_srgb());
    return woort_ret();
}
WOORT_API woort_api wojeapi_color_to_linear(void)
{
    wo_set_vec4(WOORT_RETURN_SLOT, wo_vec4(0));
    return woort_ret();
}
WOORT_API woort_api wojeapi_color_from_srgb(void)
{
    wo_set_vec4(
        WOORT_RETURN_SLOT,
        math::color::from_srgb(wo_vec4(0)).to_linear());
    return woort_ret();
}
WOORT_API woort_api wojeapi_towoo_math_quat_slerp(void)
{
    wo_set_quat(
        WOORT_RETURN_SLOT,
        math::quat::slerp(
            wo_quat(0),
            wo_quat(1),
            woort_float(2)));
    return woort_ret();
}
WOORT_API woort_api wojeapi_towoo_math_mat4_multi_vec4(void)
{
    float left_mat[16];
    wo_mat4(left_mat, 0);

    auto right_vec = wo_vec4(1);

    float result[4];
    math::mat4xvec4(result, left_mat, &right_vec.x);
    wo_set_vec4(WOORT_RETURN_SLOT, math::vec4(result[0], result[1], result[2], result[3]));
    return woort_ret();
}
WOORT_API woort_api wojeapi_towoo_math_mat4_multi_mat4(void)
{
    float left_mat[16];
    wo_mat4(left_mat, 0);

    float right_mat[16];
    wo_mat4(right_mat, 1);

    float result[16];
    math::mat4xmat4(result, left_mat, right_mat);
    wo_set_mat4(WOORT_RETURN_SLOT, result);
    return woort_ret();
}
WOORT_API woort_api wojeapi_towoo_math_quat_to_mat(void)
{
    auto quat = wo_quat(0);

    float result[16];
    quat.create_matrix(result);
    wo_set_mat4(WOORT_RETURN_SLOT, result);
    return woort_ret();
}
WOORT_API woort_api wojeapi_towoo_math_mat4_transform(void)
{
    float result[16];
    math::transform(
        result,
        wo_vec3(0),
        wo_quat(1),
        wo_vec3(2));
    wo_set_mat4(WOORT_RETURN_SLOT, result);
    return woort_ret();
}

// Fill the Woolang `array<solid_result>` from one solid Contact: one entry
// per manifold point, `solid_result{position, normal}` (world-space contact
// point and self->other normal).
// Field order must match the declarations in je/towoo/towoo.wo.
void _wo_set_solid_results(
    woort_value elem,
    woort_value val,
    woort_value arr,
    const Physics2D::CollisionResult::Contact& contact)
{
    woort_set_vec(arr);
    for (const auto& point : contact.points)
    {
        woort_set_struct(val, 2);
        wo_set_vec2(elem, point.point);
        woort_struct_set(val, 0, elem);
        wo_set_vec2(elem, point.normal);
        woort_struct_set(val, 1, elem);
        woort_vec_push(arr, val);
    }
}

// Fill the Woolang `ray_hit` struct from one RayHit:
//   ray_hit{position, normal, distance} — hit point, surface normal and
//                                         distance from the ray origin.
void _wo_set_ray_hit(
    woort_value elem,
    woort_value val,
    const Physics2D::RayResult::RayHit& hit)
{
    woort_set_struct(val, 3);
    wo_set_vec2(elem, hit.point);
    woort_struct_set(val, 0, elem);
    wo_set_vec2(elem, hit.normal);
    woort_struct_set(val, 1, elem);
    woort_struct_set_float(val, 2, hit.distance);
}

WOORT_API woort_api wojeapi_towoo_physics2d_collisionresult_all(void)
{
    woort_value stack_base;
    if (!woort_push_reserve(4, &stack_base))
        return woort_ret_panic("Stack overflow.");

    auto& collisionResult =
        wo_component<Physics2D::CollisionResult>(0, WOORT_RETURN_SLOT);

    const woort_value result_container = stack_base + 0;
    const woort_value elem = stack_base + 1;
    const woort_value val = stack_base + 2;
    const woort_value points = stack_base + 3;

    woort_set_map(result_container);
    woort_map_reserve(result_container, collisionResult.contacts.size());

    for (auto& contact : collisionResult.contacts)
    {
        _wo_set_solid_results(elem, val, points, contact);

        // Encode the stable body_id as a fake handle. Woolang treats it as an
        // opaque map key; C++ consumers can recover it via static_cast<uintptr_t>.
        void* fake_handle = reinterpret_cast<void*>(
            static_cast<uintptr_t>(contact.other_body_id));
        (void)woort_map_set_by_pointer(result_container, fake_handle, points);
    }

    return woort_ret_value(result_container);
}

WOORT_API woort_api wojeapi_towoo_physics2d_collisionresult_check(void)
{
    woort_value stack_base;
    if (!woort_push_reserve(3, &stack_base))
        return woort_ret_panic("Stack overflow.");

    auto& collisionResult =
        wo_component<Physics2D::CollisionResult>(0, WOORT_RETURN_SLOT);
    auto& rigidbody =
        wo_component<Physics2D::Rigidbody>(1, WOORT_RETURN_SLOT);

    // Look up by the stable body_id rather than by pointer, so this works
    // even when the CollisionResult was produced last PhysicsUpdate and the
    // other entity's archetype has since migrated. Uses the same pair-level
    // lookup as CollisionResult::all.
    const auto* contact = collisionResult.find(rigidbody);
    if (contact != nullptr)
    {
        woort_value ret = stack_base + 0;
        _wo_set_solid_results(stack_base + 1, stack_base + 2, ret, *contact);
        return woort_ret_option_value(ret);
    }
    return woort_ret_option_none();
}

WOORT_API woort_api wojeapi_towoo_physics2d_triggerresult_all(void)
{
    woort_value stack_base;
    if (!woort_push_reserve(2, &stack_base))
        return woort_ret_panic("Stack overflow.");

    auto& triggerResult =
        wo_component<Physics2D::TriggerResult>(0, WOORT_RETURN_SLOT);

    const woort_value result_container = stack_base + 0;
    const woort_value elem = stack_base + 1;

    woort_set_vec(result_container);

    for (auto& overlap : triggerResult.overlaps)
    {
        // Same opaque handle encoding as the CollisionResult map keys.
        void* fake_handle = reinterpret_cast<void*>(
            static_cast<uintptr_t>(overlap.other_body_id));
        woort_set_pointer(elem, fake_handle);
        woort_vec_push(result_container, elem);
    }

    return woort_ret_value(result_container);
}

WOORT_API woort_api wojeapi_towoo_physics2d_triggerresult_check(void)
{
    auto& triggerResult =
        wo_component<Physics2D::TriggerResult>(0, WOORT_RETURN_SLOT);
    auto& rigidbody =
        wo_component<Physics2D::Rigidbody>(1, WOORT_RETURN_SLOT);

    return woort_ret_bool(triggerResult.contains(rigidbody));
}

WOORT_API woort_api wojeapi_towoo_physics2d_rayresult_all(void)
{
    woort_value stack_base;
    if (!woort_push_reserve(3, &stack_base))
        return woort_ret_panic("Stack overflow.");

    auto& rayResult =
        wo_component<Physics2D::RayResult>(0, WOORT_RETURN_SLOT);

    const woort_value result_container = stack_base + 0;
    const woort_value elem = stack_base + 1;
    const woort_value val = stack_base + 2;

    woort_set_map(result_container);
    woort_map_reserve(result_container, rayResult.hits.size());

    for (auto& hit : rayResult.hits)
    {
        _wo_set_ray_hit(elem, val, hit);

        void* fake_handle = reinterpret_cast<void*>(
            static_cast<uintptr_t>(hit.other_body_id));
        (void)woort_map_set_by_pointer(result_container, fake_handle, val);
    }

    return woort_ret_value(result_container);
}

WOORT_API woort_api wojeapi_towoo_physics2d_rayresult_check(void)
{
    woort_value stack_base;
    if (!woort_push_reserve(2, &stack_base))
        return woort_ret_panic("Stack overflow.");

    auto& rayResult =
        wo_component<Physics2D::RayResult>(0, WOORT_RETURN_SLOT);
    auto& rigidbody =
        wo_component<Physics2D::Rigidbody>(1, WOORT_RETURN_SLOT);

    const auto* hit = rayResult.find(rigidbody);
    if (hit != nullptr)
    {
        woort_value ret = stack_base + 0;
        _wo_set_ray_hit(stack_base + 1, ret, *hit);
        return woort_ret_option_value(ret);
    }
    return woort_ret_option_none();
}

WOORT_API woort_api wojeapi_towoo_physics2d_rigidbody_get_body_id(void)
{
    auto& rigidbody =
        wo_component<Physics2D::Rigidbody>(0, WOORT_RETURN_SLOT);

    if (rigidbody.body_id == 0)
        return woort_ret_option_none();

    void* body_id_handle = reinterpret_cast<void*>(
        static_cast<uintptr_t>(rigidbody.body_id));
    return woort_ret_option_pointer(body_id_handle);
}

WOORT_API woort_api wojeapi_towoo_renderer_textures_bind_texture(void)
{
    auto& textures =
        wo_component<Renderer::Textures2D>(0, WOORT_RETURN_SLOT);

    const size_t pass = static_cast<size_t>(woort_int(1));
    auto* tex =
        static_cast<basic::resource<graphic::texture2d>*>(woort_gcpointer(2));

    // 所有 resource<textureN> 的共享指针布局一致（首成员即包装对象指针），
    // 因此可以安全地按 texture2d 视图读取其内部 jegl 纹理的 m_kind 字段。
    // Textures2D 组件只接受二维纹理。
    if ((*tex)->resource()->m_kind != je_gl_texture_kind_t::TEXTURE_2D)
    {
        debug::logerr(
            "Renderer::Textures2D component only accepts 2d textures.");
        return woort_ret_void();
    }

    textures.bind_texture(pass, *tex);
    return woort_ret_void();
}

WOORT_API woort_api wojeapi_towoo_renderer_textures_get_texture(void)
{
    auto& textures =
        wo_component<Renderer::Textures2D>(0, WOORT_RETURN_SLOT);
    const size_t pass = static_cast<size_t>(woort_int(1));

    auto tex = textures.get_texture(pass);

    if (tex.has_value())
    {
        return woort_ret_option_gchandle(
            new basic::resource<graphic::texture2d>(tex.value()),
            WOORT_IGNORE,
            [](void* p)
            {
                delete static_cast<basic::resource<graphic::texture2d>*>(p);
            },
            nullptr);
    }
    return woort_ret_option_none();
}

WOORT_API woort_api wojeapi_towoo_renderer_textures_array_bind_texture(void)
{
    auto& textures =
        wo_component<Renderer::Textures2DArray>(0, WOORT_RETURN_SLOT);

    const size_t pass = static_cast<size_t>(woort_int(1));
    auto* tex =
        static_cast<basic::resource<graphic::texture_array>*>(woort_gcpointer(2));

    if ((*tex)->resource()->m_kind != je_gl_texture_kind_t::TEXTURE_ARRAY)
    {
        debug::logerr(
            "Renderer::Textures2DArray component only accepts texture arrays.");
        return woort_ret_void();
    }

    textures.bind_texture(pass, *tex);
    return woort_ret_void();
}

WOORT_API woort_api wojeapi_towoo_renderer_textures_array_get_texture(void)
{
    auto& textures =
        wo_component<Renderer::Textures2DArray>(0, WOORT_RETURN_SLOT);
    const size_t pass = static_cast<size_t>(woort_int(1));

    auto tex = textures.get_texture(pass);

    if (tex.has_value())
    {
        return woort_ret_option_gchandle(
            new basic::resource<graphic::texture_array>(tex.value()),
            WOORT_IGNORE,
            [](void* p)
            {
                delete static_cast<basic::resource<graphic::texture_array>*>(p);
            },
            nullptr);
    }
    return woort_ret_option_none();
}

WOORT_API woort_api wojeapi_towoo_renderer_shape_get_vertex(void)
{
    auto& shape =
        wo_component<Renderer::Shape>(0, WOORT_RETURN_SLOT);

    if (shape.vertex.has_value())
    {
        return woort_ret_option_gchandle(
            new basic::resource<graphic::vertex>(shape.vertex.value()),
            WOORT_IGNORE,
            [](void* p)
            {
                delete static_cast<basic::resource<graphic::vertex>*>(p);
            },
            nullptr);
    }
    return woort_ret_option_none();
}

WOORT_API woort_api wojeapi_towoo_renderer_shape_set_vertex(void)
{
    auto& shape =
        wo_component<Renderer::Shape>(0, WOORT_RETURN_SLOT);

    if (woort_option_get(WOORT_RETURN_SLOT, 1))
    {
        shape.vertex.emplace(
            *static_cast<basic::resource<graphic::vertex>*>(
                woort_gcpointer(WOORT_RETURN_SLOT)));
    }
    else
    {
        shape.vertex.reset();
    }

    return woort_ret_void();
}

WOORT_API woort_api wojeapi_towoo_renderer_shaders_set_uniform_i(void)
{
    auto& shaders =
        wo_component<Renderer::Shaders>(0, WOORT_RETURN_SLOT);

    const char* name = woort_string(1);
    shaders.set_uniform(name, static_cast<int>(woort_int(2)));
    return woort_ret_void();
}

WOORT_API woort_api wojeapi_towoo_renderer_shaders_set_uniform_r(void)
{
    auto& shaders =
        wo_component<Renderer::Shaders>(0, WOORT_RETURN_SLOT);

    const char* name = woort_string(1);
    shaders.set_uniform(name, woort_float(2));
    return woort_ret_void();
}

WOORT_API woort_api wojeapi_towoo_renderer_shaders_set_uniform_v(void)
{
    auto& shaders =
        wo_component<Renderer::Shaders>(0, WOORT_RETURN_SLOT);

    const char* name = woort_string(1);
    const woort_value val = 2;

    switch (woort_struct_len(val))
    {
    case 2:
        shaders.set_uniform(name, wo_vec2(val));
        break;
    case 3:
        shaders.set_uniform(name, wo_vec3(val));
        break;
    case 4:
        shaders.set_uniform(name, wo_vec4(val));
        break;
    default:
        return woort_ret_panic("Unknown value type when set_uniform.");
    }
    return woort_ret_void();
}

WOORT_API woort_api wojeapi_towoo_renderer_shaders_set_shaders(void)
{
    auto& shaders = wo_component<Renderer::Shaders>(0, WOORT_RETURN_SLOT);

    shaders.shaders.clear();
    const size_t setting_shaders_len = woort_vec_len(1);
    for (size_t i = 0; i < setting_shaders_len; ++i)
    {
        (void)woort_vec_get(WOORT_RETURN_SLOT, 1, i);
        shaders.shaders.push_back(
            *static_cast<basic::resource<graphic::shader>*>(
                woort_gcpointer(WOORT_RETURN_SLOT)));
    }
    return woort_ret_void();
}

WOORT_API woort_api wojeapi_towoo_renderer_shaders_get_shaders(void)
{
    woort_value stack_base;
    if (!woort_push_reserve(2, &stack_base))
        return woort_ret_panic("Stack overflow.");

    auto& shaders =
        wo_component<Renderer::Shaders>(0, WOORT_RETURN_SLOT);

    const woort_value result_container = stack_base + 0;
    const woort_value elem = stack_base + 1;

    woort_set_vec(result_container);

    for (auto& shad : shaders.shaders)
    {
        woort_set_gchandle(
            elem,
            new basic::resource<graphic::shader>(shad),
            WOORT_IGNORE,
            [](void* ptr)
            {
                delete static_cast<
                    basic::resource<graphic::shader>*>(ptr);
            },
            nullptr);
        woort_vec_push(result_container, elem);
    }
    return woort_ret_value(result_container);
}

WOORT_API woort_api wojeapi_towoo_transform_translation_global_pos(void)
{
    auto& trans =
        wo_component<Transform::Translation>(0, WOORT_RETURN_SLOT);

    wo_set_vec3(WOORT_RETURN_SLOT, trans.world_position);
    return woort_ret();
}
WOORT_API woort_api wojeapi_towoo_transform_translation_global_rot(void)
{
    auto& trans =
        wo_component<Transform::Translation>(0, WOORT_RETURN_SLOT);

    wo_set_quat(WOORT_RETURN_SLOT, trans.world_rotation);
    return woort_ret();
}

WOORT_API woort_api wojeapi_towoo_transform_translation_local_scale(void)
{
    auto& trans =
        wo_component<Transform::Translation>(0, WOORT_RETURN_SLOT);

    wo_set_vec3(WOORT_RETURN_SLOT, trans.local_scale);
    return woort_ret();
}

WOORT_API woort_api wojeapi_towoo_transform_translation_parent_pos(void)
{
    auto& trans =
        wo_component<Transform::Translation>(0, WOORT_RETURN_SLOT);
    wo_set_vec3(
        WOORT_RETURN_SLOT,
        trans.get_parent_position(
            wo_option_component<Transform::LocalPosition>(1, WOORT_RETURN_SLOT),
            wo_option_component<Transform::LocalRotation>(2, WOORT_RETURN_SLOT)));
    return woort_ret();
}
WOORT_API woort_api wojeapi_towoo_transform_translation_parent_rot(void)
{
    auto& trans =
        wo_component<Transform::Translation>(0, WOORT_RETURN_SLOT);

    wo_set_quat(WOORT_RETURN_SLOT, trans.get_parent_rotation(
        wo_option_component<Transform::LocalRotation>(1, WOORT_RETURN_SLOT)));
    return woort_ret();
}

WOORT_API woort_api wojeapi_towoo_transform_translation_set_global_pos(void)
{
    auto& trans = wo_component<Transform::Translation>(
        0, WOORT_RETURN_SLOT);
    auto pos = wo_vec3(1);
    auto* lpos = wo_option_component<Transform::LocalPosition>(
        2, WOORT_RETURN_SLOT);
    auto* lrot = wo_option_component<Transform::LocalRotation>(
        3, WOORT_RETURN_SLOT);

    trans.set_global_position(pos, lpos, lrot);
    return woort_ret_void();
}
WOORT_API woort_api wojeapi_towoo_transform_translation_set_global_rot(void)
{
    auto& trans = wo_component<Transform::Translation>(
        0, WOORT_RETURN_SLOT);
    auto rot = wo_quat(1);
    auto* lrot = wo_option_component<Transform::LocalRotation>(
        2, WOORT_RETURN_SLOT);

    trans.set_global_rotation(rot, lrot);
    return woort_ret_void();
}

// ===== 动画播放控制：Animation::Animator 组件方法 =====
// 参数槽位：0 = Animation::Animator 组件包装（含组件地址），其后为各调用参数。
WOORT_API woort_api wojeapi_towoo_animation_animator_play(void)
{
    auto& animator = wo_component<Animation::Animator>(0, WOORT_RETURN_SLOT);
    animator.play(woort_string(1));
    return woort_ret_void();
}

WOORT_API woort_api wojeapi_towoo_animation_animator_crossfade(void)
{
    auto& animator = wo_component<Animation::Animator>(0, WOORT_RETURN_SLOT);
    animator.crossfade(woort_string(1), woort_float(2));
    return woort_ret_void();
}

WOORT_API woort_api wojeapi_towoo_animation_animator_stop(void)
{
    auto& animator = wo_component<Animation::Animator>(0, WOORT_RETURN_SLOT);
    animator.stop();
    return woort_ret_void();
}

WOORT_API woort_api wojeapi_towoo_animation_animator_pause(void)
{
    auto& animator = wo_component<Animation::Animator>(0, WOORT_RETURN_SLOT);
    animator.pause();
    return woort_ret_void();
}

WOORT_API woort_api wojeapi_towoo_animation_animator_resume(void)
{
    auto& animator = wo_component<Animation::Animator>(0, WOORT_RETURN_SLOT);
    animator.resume();
    return woort_ret_void();
}

WOORT_API woort_api wojeapi_towoo_animation_animator_is_playing(void)
{
    auto& animator = wo_component<Animation::Animator>(0, WOORT_RETURN_SLOT);
    return woort_ret_bool(animator.is_playing());
}

WOORT_API woort_api wojeapi_towoo_animation_animator_current_action(void)
{
    auto& animator = wo_component<Animation::Animator>(0, WOORT_RETURN_SLOT);
    const char* action = animator.current_action();
    if (action == nullptr)
        return woort_ret_option_none();
    return woort_ret_option_string(action);
}

WOORT_API woort_api wojeapi_towoo_animation_animator_duration(void)
{
    auto& animator = wo_component<Animation::Animator>(0, WOORT_RETURN_SLOT);
    return woort_ret_float(animator.duration());
}

WOORT_API woort_api wojeapi_towoo_animation_animator_progress(void)
{
    auto& animator = wo_component<Animation::Animator>(0, WOORT_RETURN_SLOT);
    return woort_ret_float(animator.progress());
}

WOORT_API woort_api wojeapi_towoo_animation_animator_events(void)
{
    // 返回本帧事件名数组；同一帧内可重复读取
    woort_value s;
    if (!woort_push_reserve(2, &s))
        return woort_ret_panic("Stack overflow.");

    const woort_value out_array = s + 0;
    const woort_value elem = s + 1;

    woort_set_vec(out_array);

    auto& animator = wo_component<Animation::Animator>(0, WOORT_RETURN_SLOT);
    const size_t event_count = animator.events_get(nullptr, 0);
    if (event_count > 0)
    {
        std::vector<const char*> names(event_count);
        animator.events_get(names.data(), event_count);
        for (const char* name : names)
        {
            woort_set_string(elem, name);
            woort_vec_push(out_array, elem);
        }
    }
    return woort_ret_value(out_array);
}

WOORT_API woort_api wojeapi_towoo_audio_source_set_buffer(void)
{
    auto& source = wo_component<Audio::Source>(0, WOORT_RETURN_SLOT);

    auto* buf =
        static_cast<basic::resource<audio::buffer>*>(woort_gcpointer(1));
    source.set_buffer(*buf);

    return woort_ret_void();
}

WOORT_API woort_api wojeapi_towoo_audio_source_get_buffer(void)
{
    auto& source = wo_component<Audio::Source>(0, WOORT_RETURN_SLOT);

    auto res = source.buffer.get_resource();
    if (res.has_value())
    {
        return woort_ret_option_gchandle(
            new basic::resource<audio::buffer>(res.value()),
            WOORT_IGNORE,
            [](void* p)
            { delete static_cast<basic::resource<audio::buffer>*>(p); },
            nullptr);
    }
    return woort_ret_option_none();
}

WOORT_API woort_api wojeapi_towoo_audio_source_get_source(void)
{
    auto& source = wo_component<Audio::Source>(0, WOORT_RETURN_SLOT);
    return woort_ret_gchandle(
        new basic::resource<audio::source>(source.source),
        WOORT_IGNORE,
        [](void* p)
        { delete static_cast<basic::resource<audio::source>*>(p); },
        nullptr);
}

WOORT_API woort_api wojeapi_towoo_audio_source_play_oneshot(void)
{
    auto& source = wo_component<Audio::Source>(0, WOORT_RETURN_SLOT);

    auto* spatial =
        wo_option_component<Audio::Spatial>(1, WOORT_RETURN_SLOT);

    auto* buf =
        static_cast<basic::resource<audio::buffer>*>(woort_gcpointer(2));

    je_audio_oneshot_desc_t desc;

    desc.m_buffer = (*buf)->handle();

    desc.m_bus = source.bus;

    // 位置、遮挡增益/闷音与衰减参数都来自 Audio::Spatial 的运行时状态；
    // 没有空间化组件时按相对听众播放。
    desc.m_spatial = spatial != nullptr && spatial->active;

    if (spatial != nullptr)
    {
        desc.m_location[0] = spatial->last_world_position.x;
        desc.m_location[1] = spatial->last_world_position.y;
        desc.m_location[2] = spatial->last_world_position.z;
    }
    else
    {
        desc.m_location[0] = 0.0f;
        desc.m_location[1] = 0.0f;
        desc.m_location[2] = 0.0f;
    }

    desc.m_gain = source.volume
        * (spatial != nullptr ? spatial->current_occlusion_gain : 1.0f);
    desc.m_pitch = source.pitch;

    desc.m_reference_distance =
        spatial != nullptr ? spatial->reference_distance : 1.0f;
    desc.m_max_distance =
        spatial != nullptr ? spatial->max_distance : 32.0f;
    desc.m_rolloff =
        spatial != nullptr ? spatial->rolloff : 1.0f;
    desc.m_lowpass_hf =
        spatial != nullptr ? spatial->current_occlusion_hf : 1.0f;

    return woort_ret_bool(je_audio_oneshot_play(&desc));
}

// 解析 UI 元素矩形；未挂 WorldLayout 时按根元素回退（anchor 相对显示区解析）。
static UserInterface::Element::resolved_rect wo_resolve_element_rect(
    const UserInterface::Element& elem,
    const UserInterface::WorldLayout* layout,
    float w, float h)
{
    if (layout != nullptr)
        return elem.resolve_layout(*layout, w, h);

    // 显示区 = 绝对0 + 逐轴相对1；锚定基准点走 base 通道（纯几何量），
    // 单位一 = 显示区按自身 ratio_unit 折算，无父链偏移。
    const UserInterface::WorldLayout::ratio_space display_rect{
        math::vec2(0.f, 0.f), math::vec2(1.f, 1.f) };
    UserInterface::WorldLayout fallback;
    fallback.base = UserInterface::Element::anchor_shift(elem.anchor, display_rect);
    fallback.unit = UserInterface::Element::fold_unit(display_rect, elem.unit_kind);
    return elem.resolve_layout(fallback, w, h);
}

WOORT_API woort_api wojeapi_towoo_userinterface_element_layout(void)
{
    woort_value stack_base;
    if (!woort_push_reserve(2, &stack_base))
        return woort_ret_panic("Stack overflow.");

    auto& elem = wo_component<UserInterface::Element>(0, WOORT_RETURN_SLOT);
    auto* layout = wo_option_component<UserInterface::WorldLayout>(
        1, WOORT_RETURN_SLOT);
    auto r = wo_vec2(2);

    auto rect = wo_resolve_element_rect(elem, layout, r.x, r.y);

    woort_set_struct(stack_base + 0, 3);

    wo_set_vec2(stack_base + 1, rect.center);
    woort_struct_set(stack_base + 0, 0, stack_base + 1);

    wo_set_vec2(stack_base + 1, rect.size);
    woort_struct_set(stack_base + 0, 1, stack_base + 1);

    wo_set_vec2(stack_base + 1, rect.pivot_offset);
    woort_struct_set(stack_base + 0, 2, stack_base + 1);

    return woort_ret_value(stack_base + 0);
}

WOORT_API woort_api wojeapi_towoo_userinterface_element_mouse_on(void)
{
    auto& elem = wo_component<UserInterface::Element>(0, WOORT_RETURN_SLOT);
    auto* layout = wo_option_component<UserInterface::WorldLayout>(
        1, WOORT_RETURN_SLOT);
    auto r = wo_vec2(2);
    auto a = woort_float(3);
    auto m = wo_vec2(4);

    auto rect = wo_resolve_element_rect(elem, layout, r.x, r.y);

    return woort_ret_bool(rect.hit_test(a, m, r.x, r.y));
}

// 解析 UI 元素的已复合显示矩形：父子层级与祖先旋转链已由布局阶段
//（TranslationUpdatingSystem）复合进 WorldLayout 的仿射系数通道，此处
// 只按 display_range（相机/显示区尺寸）像素化。返回
// (center, size, pivot_offset, total_angle, anchor_display, unit_px)：
//   center/anchor_display —— 含祖先旋转链的显示位置（不含自身角，
//       自身旋转由调用方按 total_angle 绕枢轴施加）；
//   anchor_display —— 自身偏移归零时枢轴的落点（偏移拖拽参考原点）；
//   unit_px —— 本元素相对量（offset_ratio/size_ratio）的单位一像素尺寸。
// 未挂 WorldLayout 时按根元素回退（角度 0）。
WOORT_API woort_api wojeapi_towoo_userinterface_element_display_layout(void)
{
    woort_value stack_base;
    if (!woort_push_reserve(2, &stack_base))
        return woort_ret_panic("Stack overflow.");

    auto& elem = wo_component<UserInterface::Element>(0, WOORT_RETURN_SLOT);
    auto* layout = wo_option_component<UserInterface::WorldLayout>(
        1, WOORT_RETURN_SLOT);
    auto r = wo_vec2(2);

    UserInterface::Element::resolved_rect rect;
    float total_angle = 0.f;
    math::vec2 anchor_display, unit_px;
    if (layout != nullptr)
    {
        rect = elem.resolve_display_rect(*layout, r.x, r.y);
        total_angle = layout->rotation;
        anchor_display = layout->anchor.resolve(r.x, r.y);
        unit_px = layout->unit.resolve(r.x, r.y);
    }
    else
    {
        // 显示区 = 绝对0 + 逐轴相对1；根语义回退：局部矩形即显示矩形。
        const UserInterface::WorldLayout::ratio_space display_rect{
            math::vec2(0.f, 0.f), math::vec2(1.f, 1.f) };
        UserInterface::WorldLayout fallback;
        fallback.base =
            UserInterface::Element::anchor_shift(elem.anchor, display_rect);
        fallback.unit =
            UserInterface::Element::fold_unit(display_rect, elem.unit_kind);
        rect = elem.resolve_layout(fallback, r.x, r.y);
        anchor_display =
            math::vec2(r.x / 2.f, r.y / 2.f)
            + fallback.base.resolve(r.x, r.y)
            + rect.pivot_offset;
        unit_px = fallback.unit.resolve(r.x, r.y);
    }

    woort_set_struct(stack_base + 0, 6);

    wo_set_vec2(stack_base + 1, rect.center);
    woort_struct_set(stack_base + 0, 0, stack_base + 1);

    wo_set_vec2(stack_base + 1, rect.size);
    woort_struct_set(stack_base + 0, 1, stack_base + 1);

    wo_set_vec2(stack_base + 1, rect.pivot_offset);
    woort_struct_set(stack_base + 0, 2, stack_base + 1);

    woort_set_real(stack_base + 1, total_angle);
    woort_struct_set(stack_base + 0, 3, stack_base + 1);

    wo_set_vec2(stack_base + 1, anchor_display);
    woort_struct_set(stack_base + 0, 4, stack_base + 1);

    wo_set_vec2(stack_base + 1, unit_px);
    woort_struct_set(stack_base + 0, 5, stack_base + 1);

    return woort_ret_value(stack_base + 0);
}

// ==========================================================================
// Camera::RendToFramebuffer
// ==========================================================================

WOORT_API woort_api wojeapi_towoo_camera_rendtoframebuffer_get(void)
{
    auto& rendToFramebuffer =
        wo_component<Camera::RendToFramebuffer>(0, WOORT_RETURN_SLOT);

    if (rendToFramebuffer.framebuffer.has_value())
    {
        return woort_ret_option_gchandle(
            new basic::resource<graphic::framebuffer>(
                rendToFramebuffer.framebuffer.value()),
            WOORT_IGNORE,
            [](void* p)
            {
                delete static_cast<
                    basic::resource<graphic::framebuffer>*>(p);
            },
            nullptr);
    }
    return woort_ret_option_none();
}

WOORT_API woort_api wojeapi_towoo_camera_rendtoframebuffer_set(void)
{
    auto& rendToFramebuffer =
        wo_component<Camera::RendToFramebuffer>(0, WOORT_RETURN_SLOT);

    if (woort_option_get(WOORT_RETURN_SLOT, 1))
    {
        rendToFramebuffer.framebuffer.emplace(
            *static_cast<basic::resource<graphic::framebuffer>*>(
                woort_gcpointer(WOORT_RETURN_SLOT)));
    }
    else
    {
        rendToFramebuffer.framebuffer.reset();
    }

    return woort_ret_void();
}

WOORT_API woort_api wojeapi_towoo_camera_projection_get_default_uniform_buf(void)
{
    auto& projection =
        wo_component<Camera::Projection>(0, WOORT_RETURN_SLOT);

    return woort_ret_gchandle(
        new basic::resource<graphic::uniformbuffer>(projection.default_uniform_buffer),
        WOORT_IGNORE,
        [](void* ptr)
        {
            delete (basic::resource<graphic::uniformbuffer> *)ptr;
        },
        nullptr);
}

WOORT_API woort_api wojeapi_towoo_camera_projection_get_view_mat(void)
{
    auto& projection =
        wo_component<Camera::Projection>(0, WOORT_RETURN_SLOT);

    woort_set_struct(WOORT_RETURN_SLOT, 16);
    for (size_t i = 0; i < 16; ++i)
    {
        woort_struct_set_float(
            WOORT_RETURN_SLOT,
            i,
            (reinterpret_cast<float*>(projection.view))[i]);
    }

    return woort_ret();
}

WOORT_API woort_api wojeapi_towoo_camera_projection_get_proj_mat(void)
{
    auto& projection =
        wo_component<Camera::Projection>(0, WOORT_RETURN_SLOT);

    woort_set_struct(WOORT_RETURN_SLOT, 16);
    for (size_t i = 0; i < 16; ++i)
    {
        woort_struct_set_float(
            WOORT_RETURN_SLOT,
            i,
            (reinterpret_cast<float*>(projection.projection))[i]);
    }

    return woort_ret();
}

WOORT_API woort_api wojeapi_towoo_camera_projection_get_inv_proj_mat(void)
{
    auto& projection =
        wo_component<Camera::Projection>(0, WOORT_RETURN_SLOT);

    woort_set_struct(WOORT_RETURN_SLOT, 16);
    for (size_t i = 0; i < 16; ++i)
    {
        woort_struct_set_float(
            WOORT_RETURN_SLOT,
            i,
            (reinterpret_cast<float*>(projection.inv_projection))[i]);
    }

    return woort_ret();
}

WOORT_API woort_api wojeapi_towoo_camera_projection_get_view_proj_mat(void)
{
    auto& projection =
        wo_component<Camera::Projection>(0, WOORT_RETURN_SLOT);

    woort_set_struct(WOORT_RETURN_SLOT, 16);
    for (size_t i = 0; i < 16; ++i)
    {
        woort_struct_set_float(
            WOORT_RETURN_SLOT,
            i,
            (reinterpret_cast<float*>(projection.view_projection))[i]);
    }

    return woort_ret();
}

WOORT_API woort_api wojeapi_deltatime(void)
{
    if (current_script_game_system_instance == nullptr)
        return woort_ret_panic("Cannot get deltatime from the outside of script game system.");

    return woort_ret_real(current_script_game_system_instance->deltatime());
}

WOORT_API woort_api wojeapi_smooth_deltatime(void)
{
    if (current_script_game_system_instance == nullptr)
        return woort_ret_panic("Cannot get smooth_deltatime from the outside of script game system.");

    return woort_ret_real(current_script_game_system_instance->smooth_deltatimed());
}

// ======================================================================
// towoo 类型注册绑定（je/towoo 声明，实现自 jeecs_woolang_api.cpp 迁入）
// ======================================================================
WOORT_API woort_api wojeapi_towoo_register_system(void)
{
    const je_type_info_t* result;

    const woort_U8CString name = woort_string(0);
    const woort_U8CString path = woort_string(1);

    woort_vm* const last = woort_vm_swap(nullptr);
    {
        result = je_towoo_system_register(name, path);
    }
    (void)woort_vm_swap(last);

    if (result != nullptr)
        return woort_ret_option_pointer((void*)result);

    return woort_ret_option_none();
}

WOORT_API woort_api wojeapi_towoo_unregister_system(void)
{
    je_towoo_system_unregister((const je_type_info_t*)woort_pointer(0));
    return woort_ret_void();
}

WOORT_API woort_api wojeapi_towoo_update_component(void)
{
    const woort_U8CString component_name = woort_string(0);
    const woort_U8CString component_path = woort_string(1);

    woort_vm* const last = woort_vm_swap(nullptr);

    je_file_t* const texfile = je_file_open(component_path);
    if (texfile == nullptr)
    {
        debug::logerr("Failed to register: '%s', unable to open file '%s'.",
            component_name, component_path);
    }
    else
    {
        const size_t component_size = je_file_size(texfile);
        char* const src = (char*)malloc(component_size);
        if (src == nullptr)
        {
            debug::logerr("Failed to register: '%s', out of memory.", component_name);
        }
        else
        {
            (void)je_file_read(src, sizeof(char), component_size, texfile);

            wo_CompileErrors* cerror;
            woort_CodeEnv* const cenv =
                wo_load_binary(component_path, src, component_size, &cerror);

            je_file_close(texfile);
            free(src);

            if (cenv == nullptr)
            {
                debug::logerr("Failed to register: '%s' failed to compile:\n%s",
                    component_name, wo_get_compile_error(cerror, WO_COLORFUL));
                wo_compile_errors_free(cerror);
            }
            else
            {
                woort_vm* const vmm = woort_vm_create();
                if (vmm == nullptr)
                {
                    debug::logerr(
                        "Failed to register: '%s' failed to create vm.", component_name);
                }
                else
                {
                    woort_vm* const last2 = woort_vm_swap(vmm);
                    {
                        woort_value s2;
                        if (!woort_push_reserve(2, &s2))
                        {
                            debug::logerr(
                                "Failed to register: '%s', failed to reserve stack.", component_name);
                        }
                        else if (!woort_load_extern_const(s2 + 1, cenv, "_init_towoo_component"))
                        {
                            debug::logerr("Failed to register: '%s' cannot find '_init_towoo_component' in '%s', "
                                "forget to import je/towoo/component.wo ?",
                                component_name, component_path);
                        }
                        else if (WOORT_VM_CALL_STATUS_NORMAL != woort_bootup(WOORT_IGNORE, cenv, false))
                        {
                            debug::logerr("Failed to register: '%s', init failed: '%s'.",
                                component_name, woort_vm_get_runtime_error(vmm));
                        }
                        else
                        {
                            woort_set_string(s2 + 0, component_name);
                            if (WOORT_VM_CALL_STATUS_NORMAL != woort_invoke(s2 + 1, s2 + 1))
                            {
                                debug::logerr("Failed to register: '%s', '_init_towoo_component' failed: '%s'.",
                                    component_name, woort_vm_get_runtime_error(vmm));
                            }
                            else
                            {
                                (void)woort_vm_swap(last2);
                                woort_codeenv_drop(cenv);
                                (void)woort_vm_swap(last);

                                woort_import_value(WOORT_RETURN_SLOT, vmm, s2 + 1);
                                woort_vm_close(vmm);

                                return woort_ret_option_value(WOORT_RETURN_SLOT);
                            }
                        }
                    }
                    (void)woort_vm_swap(last2);
                    woort_vm_close(vmm);
                }
                woort_codeenv_drop(cenv);
            }
        }
    }
    (void)woort_vm_swap(last);
    return woort_ret_option_none();
}

WOORT_API woort_api wojeapi_towoo_unregister_component(void)
{
    const je_type_info_t* t =
        (const je_type_info_t*)woort_pointer(0);

    je_typing_unregister(t);

    return woort_ret_void();
}

WOORT_API woort_api wojeapi_towoo_update_api(void)
{
    woort_vm* const last = woort_vm_swap(nullptr);
    {
        je_towoo_api_update();
    }
    (void)woort_vm_swap(last);

    return woort_ret_void();
}
