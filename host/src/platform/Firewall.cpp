#include "Firewall.hpp"

#ifdef _WIN32

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <netfw.h>
#include <oleauto.h>
#include <shellapi.h>

#include <cwctype>

#include "Win32Util.hpp"

#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "oleaut32.lib")
#pragma comment(lib, "shell32.lib")

namespace pv::platform {

namespace {

// COM for the calling thread, for the life of the object.
struct ComScope {
    HRESULT hr;
    ComScope() : hr(CoInitializeEx(NULL, COINIT_MULTITHREADED)) {}
    ~ComScope() {
        if (SUCCEEDED(hr)) CoUninitialize();
    }
    // RPC_E_CHANGED_MODE: the thread already has COM in another mode, which works as well.
    bool ok() const { return SUCCEEDED(hr) || hr == RPC_E_CHANGED_MODE; }
};

template <class T> struct Ptr {
    T* p = nullptr;
    ~Ptr() {
        if (p) p->Release();
    }
    T** put() { return &p; }
    T* operator->() const { return p; }
    explicit operator bool() const { return p != nullptr; }
};

struct Bstr {
    BSTR b = nullptr;
    Bstr() = default;
    explicit Bstr(const std::string& s) : b(SysAllocString(widen(s).c_str())) {}
    ~Bstr() {
        if (b) SysFreeString(b);
    }
    BSTR* put() { return &b; }
    std::string str() const { return b ? narrow(std::wstring(b, SysStringLen(b))) : std::string(); }
};

std::string hr_text(const char* what, HRESULT hr) {
    char buf[32];
    snprintf(buf, sizeof buf, "0x%08lX", (unsigned long)hr);
    return std::string(what) + ": " + win_error((unsigned long)hr) + " [" + buf + "]";
}

FwOutcome failure(const char* what, HRESULT hr) {
    FwOutcome o;
    o.result = hr == E_ACCESSDENIED ? FwResult::NotAllowed : FwResult::Failed;
    o.detail = hr_text(what, hr);
    return o;
}

std::wstring lower(std::wstring s) {
    for (wchar_t& c : s) c = (wchar_t)std::towlower(c);
    for (wchar_t& c : s)
        if (c == L'/') c = L'\\';
    return s;
}

bool open_policy(Ptr<INetFwPolicy2>& policy, Ptr<INetFwRules>& rules, FwOutcome* fail) {
    HRESULT hr = CoCreateInstance(__uuidof(NetFwPolicy2), NULL, CLSCTX_INPROC_SERVER, __uuidof(INetFwPolicy2), (void**)policy.put());
    if (FAILED(hr)) return *fail = failure("cannot open the firewall settings", hr), false;
    hr = policy->get_Rules(rules.put());
    if (FAILED(hr)) return *fail = failure("cannot read the firewall rules", hr), false;
    return true;
}

// Calls `f(rule)` for every rule; stops when it returns false.
template <class F> HRESULT each_rule(INetFwRules* rules, F&& f) {
    Ptr<IUnknown> unknown;
    HRESULT hr = rules->get__NewEnum(unknown.put());
    if (FAILED(hr)) return hr;
    Ptr<IEnumVARIANT> it;
    hr = unknown->QueryInterface(__uuidof(IEnumVARIANT), (void**)it.put());
    if (FAILED(hr)) return hr;
    for (;;) {
        VARIANT v;
        VariantInit(&v);
        ULONG got = 0;
        hr = it->Next(1, &v, &got);
        if (hr != S_OK || got == 0) {
            VariantClear(&v);
            if (FAILED(hr)) return hr;
            break;
        }
        bool more = true;
        if (v.vt == VT_DISPATCH && v.pdispVal) {
            Ptr<INetFwRule> rule;
            if (SUCCEEDED(v.pdispVal->QueryInterface(__uuidof(INetFwRule), (void**)rule.put()))) more = f(rule.p);
        }
        VariantClear(&v);
        if (!more) break;
    }
    return S_OK;
}

// The firewall returns an empty variant or an empty array for an unset interface list.
template<class Read>
bool no_interfaces(Read read) {
    VARIANT value;
    VariantInit(&value);
    bool empty = false;
    if (SUCCEEDED(read(&value))) {
        empty = value.vt == VT_EMPTY || value.vt == VT_NULL;
        if ((value.vt & VT_ARRAY) && !(value.vt & VT_BYREF) && value.parray) {
            LONG lo = 0, hi = 0;
            empty = SafeArrayGetDim(value.parray) == 1 &&
                    SUCCEEDED(SafeArrayGetLBound(value.parray, 1, &lo)) &&
                    SUCCEEDED(SafeArrayGetUBound(value.parray, 1, &hi)) && hi < lo;
        }
    }
    VariantClear(&value);
    return empty;
}

FwRule read_rule(INetFwRule* r) {
    FwRule out;
    Bstr name, program;
    r->get_Name(name.put());
    r->get_ApplicationName(program.put());
    out.name = name.str();
    out.program = program.str();
    NET_FW_RULE_DIRECTION dir = NET_FW_RULE_DIR_IN;
    out.inbound = SUCCEEDED(r->get_Direction(&dir)) && dir == NET_FW_RULE_DIR_IN;
    NET_FW_ACTION action = NET_FW_ACTION_ALLOW;
    r->get_Action(&action);
    out.block = action == NET_FW_ACTION_BLOCK;
    VARIANT_BOOL enabled = VARIANT_FALSE;
    r->get_Enabled(&enabled);
    out.enabled = enabled != VARIANT_FALSE;
    long protocol = NET_FW_IP_PROTOCOL_ANY;
    out.protocol = FAILED(r->get_Protocol(&protocol)) ? "unknown"
                   : protocol == NET_FW_IP_PROTOCOL_ANY ? "any"
                   : protocol == NET_FW_IP_PROTOCOL_TCP ? "tcp"
                   : protocol == NET_FW_IP_PROTOCOL_UDP ? "udp"
                                                        : std::to_string(protocol);
    long profiles = 0;
    r->get_Profiles(&profiles);
    out.profiles = (int)(profiles & 7);
    Bstr local, remote, types, service;
    out.unrestricted =
        SUCCEEDED(r->get_LocalAddresses(local.put())) && local.str() == "*" &&
        SUCCEEDED(r->get_RemoteAddresses(remote.put())) && remote.str() == "*" &&
        SUCCEEDED(r->get_InterfaceTypes(types.put())) && types.b && lower(types.b) == L"all" &&
        SUCCEEDED(r->get_ServiceName(service.put())) && service.str().empty() &&
        no_interfaces([&](VARIANT* value) { return r->get_Interfaces(value); });
    return out;
}

int count_named(INetFwRules* rules, const std::wstring& name) {
    int n = 0;
    each_rule(rules, [&](INetFwRule* r) {
        Bstr b;
        if (SUCCEEDED(r->get_Name(b.put())) && b.b && name == std::wstring(b.b, SysStringLen(b.b))) n++;
        return true;
    });
    return n;
}

// Removes every rule named `name`. Remove() takes one per call.
FwOutcome remove_named(INetFwRules* rules, const std::string& name) {
    const std::wstring w = widen(name);
    for (int guard = 0; guard < 64; guard++) {
        if (count_named(rules, w) == 0) return {FwResult::Ok, ""};
        Bstr b(name);
        const HRESULT hr = rules->Remove(b.b);
        if (FAILED(hr)) return failure("cannot remove the old rule", hr);
    }
    return {FwResult::Failed, "rules named \"" + name + "\" kept coming back"};
}

FwOutcome check_policy(INetFwPolicy2* policy) {
    NET_FW_MODIFY_STATE state = NET_FW_MODIFY_STATE_OK;
    if (SUCCEEDED(policy->get_LocalPolicyModifyState(&state)) && state == NET_FW_MODIFY_STATE_GP_OVERRIDE)
        return {FwResult::PolicyLocks, "this computer's group policy decides the firewall rules (NET_FW_MODIFY_STATE_GP_OVERRIDE)"};
    return {FwResult::Ok, ""};
}

} // namespace

bool fw_profiles_protected() {
    ComScope com;
    if (!com.ok()) return false;
    Ptr<INetFwPolicy2> policy;
    Ptr<INetFwRules> rules;
    FwOutcome fail;
    if (!open_policy(policy, rules, &fail)) return false;
    NET_FW_MODIFY_STATE state;
    if (FAILED(policy->get_LocalPolicyModifyState(&state)) || state != NET_FW_MODIFY_STATE_OK) return false;
    for (auto profile : {NET_FW_PROFILE2_DOMAIN, NET_FW_PROFILE2_PRIVATE, NET_FW_PROFILE2_PUBLIC}) {
        VARIANT_BOOL enabled = VARIANT_FALSE;
        if (FAILED(policy->get_FirewallEnabled(profile, &enabled)) || enabled != VARIANT_TRUE ||
            !no_interfaces([&](VARIANT* value) { return policy->get_ExcludedInterfaces(profile, value); }))
            return false;
    }
    return true;
}

FwOutcome fw_list(const std::string& name, const std::string& program, std::vector<FwRule>* out) {
    out->clear();
    ComScope com;
    if (!com.ok()) return failure("cannot start COM", com.hr);
    Ptr<INetFwPolicy2> policy;
    Ptr<INetFwRules> rules;
    FwOutcome fail;
    if (!open_policy(policy, rules, &fail)) return fail;
    const std::wstring wname = widen(name), wprogram = lower(widen(program));
    const HRESULT hr = each_rule(rules.p, [&](INetFwRule* r) {
        Bstr n, p;
        r->get_Name(n.put());
        r->get_ApplicationName(p.put());
        const bool by_name = !wname.empty() && n.b && wname == std::wstring(n.b, SysStringLen(n.b));
        const bool by_program = !wprogram.empty() && p.b && wprogram == lower(std::wstring(p.b, SysStringLen(p.b)));
        if (by_name || by_program) out->push_back(read_rule(r));
        return true;
    });
    if (FAILED(hr)) return failure("cannot list the firewall rules", hr);
    return {FwResult::Ok, ""};
}

FwOutcome fw_replace(const FwRuleSpec& spec) {
    ComScope com;
    if (!com.ok()) return failure("cannot start COM", com.hr);
    Ptr<INetFwPolicy2> policy;
    Ptr<INetFwRules> rules;
    FwOutcome o;
    if (!open_policy(policy, rules, &o)) return o;
    if ((o = check_policy(policy.p)).result != FwResult::Ok) return o;
    if ((o = remove_named(rules.p, spec.name)).result != FwResult::Ok) return o;
    Ptr<INetFwRule> rule;
    HRESULT hr = CoCreateInstance(__uuidof(NetFwRule), NULL, CLSCTX_INPROC_SERVER, __uuidof(INetFwRule), (void**)rule.put());
    if (FAILED(hr)) return failure("cannot make a firewall rule", hr);
    Bstr name(spec.name), group(spec.group), description(spec.description), program(spec.program), all("All");
    rule->put_Name(name.b);
    rule->put_Grouping(group.b);
    rule->put_Description(description.b);
    rule->put_ApplicationName(program.b);
    rule->put_Protocol(NET_FW_IP_PROTOCOL_ANY);
    rule->put_Direction(NET_FW_RULE_DIR_IN);
    rule->put_Action(NET_FW_ACTION_BLOCK);
    rule->put_InterfaceTypes(all.b);
    rule->put_Profiles(NET_FW_PROFILE2_ALL);
    rule->put_Enabled(VARIANT_TRUE);
    hr = rules->Add(rule.p);
    if (FAILED(hr)) return failure("cannot add the rule", hr);
    return {FwResult::Ok, ""};
}

FwOutcome fw_remove(const std::string& name) {
    ComScope com;
    if (!com.ok()) return failure("cannot start COM", com.hr);
    Ptr<INetFwPolicy2> policy;
    Ptr<INetFwRules> rules;
    FwOutcome o;
    if (!open_policy(policy, rules, &o)) return o;
    return remove_named(rules.p, name);
}

ElevateOutcome run_elevated(const std::string& exe_utf8, const std::string& args_utf8) {
    ElevateOutcome out;
    const std::wstring exe = widen(exe_utf8), args = widen(args_utf8);
    SHELLEXECUTEINFOW sei = {};
    sei.cbSize = sizeof sei;
    // No error boxes from the shell: a refusal is shown by the app, gently.
    sei.fMask = SEE_MASK_NOCLOSEPROCESS | SEE_MASK_NOASYNC | SEE_MASK_FLAG_NO_UI;
    sei.lpVerb = L"runas";
    sei.lpFile = exe.c_str();
    sei.lpParameters = args.c_str();
    sei.nShow = SW_HIDE;
    if (!ShellExecuteExW(&sei)) {
        const DWORD e = GetLastError();
        out.result = e == ERROR_CANCELLED ? ElevateResult::Declined : ElevateResult::CannotStart;
        out.detail = "ShellExecuteEx runas: " + win_error(e);
        return out;
    }
    if (!sei.hProcess) {
        out.result = ElevateResult::CannotStart;
        out.detail = "the helper started without a process handle";
        return out;
    }
    // The helper only touches one rule: a minute is far more than it needs.
    if (WaitForSingleObject(sei.hProcess, 60000) != WAIT_OBJECT_0) {
        CloseHandle(sei.hProcess);
        out.result = ElevateResult::CannotStart;
        out.detail = "the helper did not finish within 60 s";
        return out;
    }
    DWORD code = 1;
    GetExitCodeProcess(sei.hProcess, &code);
    CloseHandle(sei.hProcess);
    out.result = ElevateResult::Done;
    out.exit_code = code;
    return out;
}

} // namespace pv::platform

#else // not Windows

namespace pv::platform {

bool fw_profiles_protected() { return false; }
FwOutcome fw_list(const std::string&, const std::string&, std::vector<FwRule>* out) {
    out->clear();
    return {FwResult::Unsupported, "no Windows firewall here"};
}
FwOutcome fw_replace(const FwRuleSpec&) { return {FwResult::Unsupported, "no Windows firewall here"}; }
FwOutcome fw_remove(const std::string&) { return {FwResult::Unsupported, "no Windows firewall here"}; }
ElevateOutcome run_elevated(const std::string&, const std::string&) {
    return {ElevateResult::Unsupported, 0, "no elevation here"};
}

} // namespace pv::platform

#endif
