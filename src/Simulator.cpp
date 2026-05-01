// SPDX-License-Identifier: MIT
#include "iplusplusdme/Simulator.hpp"

#include <cstdio>
#include <stdexcept>
#include <variant>

namespace iplusplusdme {

namespace {

// Helpers ---------------------------------------------------------------------

NumberArg numFrom(double v) {
    char buf[64];
    // Trim trailing zeros for nicer output, while staying inside the
    // 16-digit limit (spec 6.1.4.2).
    std::snprintf(buf, sizeof(buf), "%.6g", v);
    return NumberArg{ buf };
}

double numToDouble(const NumberArg& n) {
    try { return std::stod(n.text); } catch (...) { return 0.0; }
}

// Find the first Property with `name` in a Method's args; returns nullptr if
// missing. Useful for things like "GoTo(X(100), Y(150))" - we look up X/Y/Z.
const Property* findProperty(const Method& m, const std::string& name) {
    for (const auto& a : m.args) {
        if (auto* sp = std::get_if<std::shared_ptr<Property>>(&a)) {
            if (*sp && (*sp)->name == name) return sp->get();
        }
    }
    return nullptr;
}

} // namespace

Simulator::Simulator() {
    // Seed a default coordinate system.
    csys_["MachineCsy"] = {0,0,0, 0,0,0};
    csys_["PartCsy"]    = {0,0,0, 0,0,0};
    registerAll();
}

void Simulator::setMachineClass(std::string s) {
    std::lock_guard<std::mutex> lk(stateMu_);
    machineClass_ = std::move(s);
}

void Simulator::registerAll() {
    using H = MethodHandler;

#define BIND(name) \
    registerHandler(#name, H([this](TransactionContext& c, const Method& m){ on##name(c, m); }))

    BIND(StartSession);
    BIND(EndSession);
    BIND(GetDMEVersion);
    BIND(GetMachineClass);
    BIND(Home);
    BIND(IsHomed);
    BIND(EnableUser);
    BIND(DisableUser);
    BIND(IsUserEnabled);
    BIND(Get);
    BIND(GoTo);
    BIND(PtMeas);
    BIND(SetCoordSystem);
    BIND(GetCoordSystem);
    BIND(SetCsyTransformation);

    registerHandler("ClearAllErrors",
        H([this](TransactionContext& c, const Method& m){ onClearAll(c, m); }));
    registerHandler("StopAllDaemons",
        H([this](TransactionContext& c, const Method& m){ onStopAllDaemons(c, m); }));

#undef BIND
}

// ---- session ----------------------------------------------------------------

void Simulator::onStartSession(TransactionContext&, const Method&) {
    // Spec 6.3.1.1: implicit ClearAllErrors, etc. Implemented at framework
    // level by clearing soft state below.
    // Mark the session active. The Server class keeps track of inSession_
    // per Session, but since handlers run inside a Session, we need a hook.
    // We use a side-channel via Server: locate the Session that triggered
    // this call. As a simpler approach, we record the in-session flag here
    // using TransactionContext's writes; but we still need the Session.
    // For this reference implementation we accept that the protocol-level
    // flag is set when StartSession() is acknowledged, and the framework
    // routes subsequent commands accordingly. Since Session::inSession_ is
    // toggled by the Server itself when it sees these names, we don't need
    // any state here.
    // (See Server::processLine - we add the toggle there in this reference
    // implementation by checking method name AFTER the handler runs.)
}

void Simulator::onEndSession(TransactionContext&, const Method&) {
    // Same comment as StartSession.
    // Reset volatile state per spec 6.3.1.2 remarks.
    std::lock_guard<std::mutex> lk(stateMu_);
    userEnabled_ = false;
}

void Simulator::onClearAll(TransactionContext&, const Method&) {
    // No-op for this reference simulator; any error condition we raise is
    // transient to a single transaction.
}

void Simulator::onStopAllDaemons(TransactionContext& ctx, const Method& m) {
    // Spec 6.3.1.4: error 0512 if no daemons active. Our simulator
    // currently doesn't spawn daemons, so always "no daemons".
    ctx.sendError(error_codes::NoDaemonsActive, m.name);
}

// ---- DME identity / state ---------------------------------------------------

void Simulator::onGetDMEVersion(TransactionContext& ctx, const Method&) {
    // Spec 6.3.2.1: returns a string. We emit a single Data line with one
    // PropData-style payload; here we use a simple Property "Version" since
    // the reference text does not pin one canonical form.
    Property p;
    p.name = "DMEVersion";
    p.args = { NumberArg{"1"}, NumberArg{"7"} }; // major, minor
    ctx.sendData({p});
}

void Simulator::onGetMachineClass(TransactionContext& ctx, const Method&) {
    // Spec 6.3.2.8: data is the descriptive class string. We return it
    // wrapped as a quoted string in a "MachineClass" property of one number?
    // The spec example shows e.g.:
    //    GetMachineClass(CartCMM_ToolChanger_TouchTrigger_Fixed)
    // i.e. the data is a Method form, not a Property form. We emit raw.
    std::string klass;
    {
        std::lock_guard<std::mutex> lk(stateMu_);
        klass = machineClass_;
    }
    // Build "<tag> # <klass>" by feeding a fake property with no parens?
    // The spec sample uses a Method body. We approximate by a single
    // BasicName argument inside a 1-arg Property.
    Property p;
    p.name = klass;
    ctx.sendData({p}); // emits "<tag> # <klass>()"
}

void Simulator::onHome(TransactionContext&, const Method&) {
    std::lock_guard<std::mutex> lk(stateMu_);
    homed_      = true;
    position_   = {0.0, 0.0, 0.0};
}

void Simulator::onIsHomed(TransactionContext& ctx, const Method&) {
    std::lock_guard<std::mutex> lk(stateMu_);
    Property p; p.name = "IsHomed";
    p.args = { NumberArg{ homed_ ? "1" : "0" } };
    ctx.sendData({p});
}

void Simulator::onEnableUser(TransactionContext&, const Method&) {
    std::lock_guard<std::mutex> lk(stateMu_);
    userEnabled_ = true;
}

void Simulator::onDisableUser(TransactionContext&, const Method&) {
    std::lock_guard<std::mutex> lk(stateMu_);
    userEnabled_ = false;
}

void Simulator::onIsUserEnabled(TransactionContext& ctx, const Method&) {
    std::lock_guard<std::mutex> lk(stateMu_);
    Property p; p.name = "IsUserEnabled";
    p.args = { NumberArg{ userEnabled_ ? "1" : "0" } };
    ctx.sendData({p});
}

// ---- motion -----------------------------------------------------------------

void Simulator::onGet(TransactionContext& ctx, const Method& m) {
    // Spec 6.3.2.11: Get(X(), Y(), Z(), Tool.A(), ...)
    // Reply with each requested axis filled in with current value.
    std::vector<Property> reply;
    std::lock_guard<std::mutex> lk(stateMu_);
    for (const auto& a : m.args) {
        auto* sp = std::get_if<std::shared_ptr<Property>>(&a);
        if (!sp || !*sp) continue;
        const std::string& n = (*sp)->name;
        Property out; out.name = n;
        if      (n == "X") out.args = { numFrom(position_[0]) };
        else if (n == "Y") out.args = { numFrom(position_[1]) };
        else if (n == "Z") out.args = { numFrom(position_[2]) };
        else {
            // Unknown axis - report zero rather than fail; vendors may
            // override this handler for richer behaviour.
            out.args = { numFrom(0.0) };
        }
        reply.push_back(std::move(out));
    }
    if (reply.empty()) {
        ctx.sendError(error_codes::IncorrectArguments, m.name,
                      "Get requires at least one axis property");
        return;
    }
    ctx.sendData(reply);
}

void Simulator::onGoTo(TransactionContext& ctx, const Method& m) {
    // Spec 6.3.2.12: Move to target. Update X/Y/Z if supplied.
    std::lock_guard<std::mutex> lk(stateMu_);
    if (auto* px = findProperty(m, "X"); px && !px->args.empty())
        position_[0] = numToDouble(px->args[0]);
    if (auto* py = findProperty(m, "Y"); py && !py->args.empty())
        position_[1] = numToDouble(py->args[0]);
    if (auto* pz = findProperty(m, "Z"); pz && !pz->args.empty())
        position_[2] = numToDouble(pz->args[0]);

    // Simple machine-volume check (1000mm cube) for demonstration of the
    // "Machine limit encountered" error path (spec 6.2.3.1 example).
    const double L = 1000.0;
    for (double v : position_) {
        if (v > L || v < -L) {
            ctx.sendError(error_codes::MachineLimitEncountered, m.name);
            return;
        }
    }
}

void Simulator::onPtMeas(TransactionContext& ctx, const Method& m) {
    // Spec 6.3.2.x: simulate a probing event by reporting the target as the
    // measured point with a small offset.
    std::lock_guard<std::mutex> lk(stateMu_);
    if (auto* px = findProperty(m, "X"); px && !px->args.empty())
        position_[0] = numToDouble(px->args[0]);
    if (auto* py = findProperty(m, "Y"); py && !py->args.empty())
        position_[1] = numToDouble(py->args[0]);
    if (auto* pz = findProperty(m, "Z"); pz && !pz->args.empty())
        position_[2] = numToDouble(pz->args[0]);

    Property X; X.name = "X"; X.args = { numFrom(position_[0]) };
    Property Y; Y.name = "Y"; Y.args = { numFrom(position_[1]) };
    Property Z; Z.name = "Z"; Z.args = { numFrom(position_[2]) };
    ctx.sendData({X, Y, Z});
}

// ---- coordinate systems -----------------------------------------------------

void Simulator::onSetCoordSystem(TransactionContext& ctx, const Method& m) {
    // Spec 6.3.3.x: SetCoordSystem(CsyName)
    if (m.args.empty()) {
        ctx.sendError(error_codes::IncorrectArguments, m.name);
        return;
    }
    std::string name;
    if (auto* na = std::get_if<NameArg>(&m.args[0])) name = na->name;
    else if (auto* sa = std::get_if<StringArg>(&m.args[0])) name = sa->value;
    else {
        ctx.sendError(error_codes::BadArgument, m.name);
        return;
    }
    std::lock_guard<std::mutex> lk(stateMu_);
    if (csys_.find(name) == csys_.end()) {
        ctx.sendError(error_codes::CoordSystemNotFound, m.name);
        return;
    }
    activeCsy_ = std::move(name);
}

void Simulator::onGetCoordSystem(TransactionContext& ctx, const Method&) {
    std::lock_guard<std::mutex> lk(stateMu_);
    Property p; p.name = activeCsy_;
    ctx.sendData({p});
}

void Simulator::onSetCsyTransformation(TransactionContext& ctx, const Method& m) {
    // Spec 7.4 example: SetCsyTransformation(PartCsy, tx, ty, tz, rx, ry, rz)
    if (m.args.size() != 7) {
        ctx.sendError(error_codes::IncorrectArguments, m.name);
        return;
    }
    std::string name;
    if (auto* na = std::get_if<NameArg>(&m.args[0])) name = na->name;
    else {
        ctx.sendError(error_codes::BadArgument, m.name);
        return;
    }
    std::array<double,6> v{};
    for (int i = 0; i < 6; ++i) {
        auto* num = std::get_if<NumberArg>(&m.args[i + 1]);
        if (!num) {
            ctx.sendError(error_codes::BadArgument, m.name);
            return;
        }
        v[i] = numToDouble(*num);
    }
    std::lock_guard<std::mutex> lk(stateMu_);
    csys_[std::move(name)] = v;
}

} // namespace iplusplusdme
