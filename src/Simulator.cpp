// SPDX-License-Identifier: MIT
#include "iplusplusdme/Simulator.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <set>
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

bool hasPrefix(const std::string& s, const std::string& p) {
    return s.size() >= p.size() && s.compare(0, p.size(), p) == 0;
}

bool hasSuffix(const std::string& s, const std::string& suf) {
    return s.size() >= suf.size() &&
           s.compare(s.size() - suf.size(), suf.size(), suf) == 0;
}

bool containsString(const std::vector<std::string>& xs, const std::string& v) {
    return std::find(xs.begin(), xs.end(), v) != xs.end();
}

} // namespace

void seedProperties(std::map<std::string, double>& p);

Simulator::Simulator() {
    // Seed a default coordinate system.
    csys_["MachineCsy"] = {0,0,0, 0,0,0};
    csys_["PartCsy"]    = {0,0,0, 0,0,0};
    csys_["MoveableMachineCsy"] = {0,0,0, 0,0,0};
    csys_["MultipleArmCsy"]     = {0,0,0, 0,0,0};
    csys_["RotaryTableVarCsy"]  = {0,0,0, 0,0,0};
    csys_["RotaryTableFixCsy"]  = {0,0,0, 0,0,0};
    csys_["JogDisplayCsy"]      = {0,0,0, 0,0,0};
    csys_["JogMoveCsy"]         = {0,0,0, 0,0,0};
    csys_["SensorCsy"]          = {0,0,0, 0,0,0};
    // Initialise default property values (spec 6.3.6 / 6.3.7 / 6.4).
    seedProperties(props_);
    // Default OnPtMeasReport format per spec 6.3.1.1.
    ptMeasReportFormat_ = {"X", "Y", "Z"};
    registerAll();
}


// ---------------------------------------------------------------------------
// Default property values (spec 6.3.6 GoToPar block, 6.3.7 PtMeasPar block)
// "Act" values are the ones the client can change via SetProp.
// "Min", "Max", "Def" are read-only for the client.
// ---------------------------------------------------------------------------
void seedProperties(std::map<std::string, double>& p) {
    // Design question:
    // Which vendor-specific properties should be exposed in addition to the
    // base I++ properties below? This simulator currently exposes only the
    // base subset used by GetProp/SetProp/EnumProp/EnumAllProp.

    // Tool.GoToPar – Speed
    p["Tool.GoToPar.Speed.Min"] = 1.0;
    p["Tool.GoToPar.Speed.Max"] = 500.0;
    p["Tool.GoToPar.Speed.Def"] = 100.0;
    p["Tool.GoToPar.Speed.Act"] = 100.0;
    // Tool.GoToPar – Accel
    p["Tool.GoToPar.Accel.Min"] = 1.0;
    p["Tool.GoToPar.Accel.Max"] = 1000.0;
    p["Tool.GoToPar.Accel.Def"] = 200.0;
    p["Tool.GoToPar.Accel.Act"] = 200.0;
    // Tool.PtMeasPar – Speed
    p["Tool.PtMeasPar.Speed.Min"] = 1.0;
    p["Tool.PtMeasPar.Speed.Max"] = 100.0;
    p["Tool.PtMeasPar.Speed.Def"] = 10.0;
    p["Tool.PtMeasPar.Speed.Act"] = 10.0;
    // Tool.PtMeasPar – Accel
    p["Tool.PtMeasPar.Accel.Min"] = 1.0;
    p["Tool.PtMeasPar.Accel.Max"] = 500.0;
    p["Tool.PtMeasPar.Accel.Def"] = 100.0;
    p["Tool.PtMeasPar.Accel.Act"] = 100.0;
    // Tool.PtMeasPar – Approach
    p["Tool.PtMeasPar.Approach.Min"] = 0.0;
    p["Tool.PtMeasPar.Approach.Max"] = 50.0;
    p["Tool.PtMeasPar.Approach.Def"] = 2.0;
    p["Tool.PtMeasPar.Approach.Act"] = 2.0;
    // Tool.PtMeasPar – Search
    p["Tool.PtMeasPar.Search.Min"] = 0.0;
    p["Tool.PtMeasPar.Search.Max"] = 50.0;
    p["Tool.PtMeasPar.Search.Def"] = 5.0;
    p["Tool.PtMeasPar.Search.Act"] = 5.0;
    // Tool.PtMeasPar – Retract
    p["Tool.PtMeasPar.Retract.Min"] = -50.0;
    p["Tool.PtMeasPar.Retract.Max"] =  50.0;
    p["Tool.PtMeasPar.Retract.Def"] =  2.0;
    p["Tool.PtMeasPar.Retract.Act"] =  2.0;
    // Tool.ScanPar – Speed
    p["Tool.ScanPar.Speed.Min"] = 1.0;
    p["Tool.ScanPar.Speed.Max"] = 100.0;
    p["Tool.ScanPar.Speed.Def"] = 10.0;
    p["Tool.ScanPar.Speed.Act"] = 10.0;
    // Tool.ScanPar – Accel
    p["Tool.ScanPar.Accel.Min"] = 1.0;
    p["Tool.ScanPar.Accel.Max"] = 500.0;
    p["Tool.ScanPar.Accel.Def"] = 100.0;
    p["Tool.ScanPar.Accel.Act"] = 100.0;
    // Tool.ScanPar – Retract
    p["Tool.ScanPar.Retract.Min"] = -50.0;
    p["Tool.ScanPar.Retract.Max"] =  50.0;
    p["Tool.ScanPar.Retract.Def"] =  2.0;
    p["Tool.ScanPar.Retract.Act"] =  2.0;
    // Part properties (spec 6.4)
    p["Part.Temperature"]       = 20.0;   // default 20 C per spec 6.4.1
    p["Part.XpanCoefficient"]   =  0.0;   // default 0 per spec 6.4.3
    p["Part.Approach"]          =  0.0;   // default 0 per spec 6.4.6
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
    BIND(OnPtMeasReport);
    BIND(OnMoveReportE);
    BIND(GetErrStatusE);
    BIND(GetXtdErrStatus);
    BIND(Tool);
    BIND(FindTool);
    BIND(FoundTool);
    BIND(ChangeTool);
    BIND(SetTool);
    BIND(AlignTool);
    BIND(GoToPar);
    BIND(PtMeasPar);
    BIND(EnumTools);
    BIND(Q);
    BIND(ER);
    BIND(GetChangeToolAction);
    BIND(EnumToolCollection);
    BIND(EnumAllToolCollections);
    BIND(OpenToolCollection);
    BIND(IJKAct);
    BIND(PtMeasSelfCenter);
    BIND(PtMeasSelfCenterLocked);
    BIND(ReadAllTemperatures);
    BIND(SetCoordSystem);
    BIND(GetCoordSystem);
    BIND(SetCsyTransformation);
    BIND(GetCsyTransformation);
    BIND(X);
    BIND(Y);
    BIND(Z);
    BIND(IJK);
    BIND(R);
    BIND(SaveActiveCoordSystem);
    BIND(LoadCoordSystem);
    BIND(DeleteCoordSystem);
    BIND(EnumCoordSystems);
    BIND(GetNamedCsyTransformation);
    BIND(SaveNamedCsyTransformation);
    BIND(StopDaemon);
    BIND(AbortE);
    BIND(GetErrorInfo);
    BIND(GetProp);
    BIND(GetPropE);
    BIND(SetProp);
    BIND(EnumProp);
    BIND(EnumAllProp);

    // ---- 6.4 Part Methods ----
    BIND(Temperature);
    BIND(XpanCoefficient);
    BIND(Approach);

    // ---- 6.3.5 Tool Methods ----
    BIND(ScanPar);
    BIND(ReQualify);

    // ---- Chapter 11 Scanning ----
    BIND(ScanOnCircle);
    BIND(ScanOnCircleHint);
    BIND(ScanOnLine);
    BIND(ScanOnLineHint);
    BIND(ScanOnCurve);
    BIND(ScanOnCurveDensity);
    BIND(ScanOnCurveHint);
    BIND(ScanOnHelix);
    BIND(ScanUnknown);
    BIND(ScanInPlane);
    BIND(ScanInPlaneEndIsSphere);
    BIND(ScanInPlaneEndIsPlane);
    BIND(ScanInCylEndIsSphere);
    BIND(ScanInCylEndIsPlane);
    BIND(ScanInCylEndIsCyl);
    BIND(ScanAxialLine);
    BIND(ScanAxialLineHint);
    BIND(ScanAxialLineEndIsSphere);
    BIND(ScanAxialLineEndIsPlane);
    BIND(ScanAxialLineEndIsCyl);
    BIND(ScanRadialLine);
    BIND(ScanRadialLineHint);
    BIND(ScanRadialLineEndIsSphere);
    BIND(ScanRadialLineEndIsPlane);
    BIND(ScanRadialLineEndIsCyl);
    BIND(ScanSphericalSelfCenter);
    BIND(OnScanReport);

    // ---- Chapter 12 Rotary Table ----
    BIND(AlignPart);
    BIND(EnableRotaryTableVarCsy);

    // ---- Chapter 13 Form Tester ----
    BIND(CenterPart);
    BIND(TiltPart);
    BIND(TiltCenterPart);
    BIND(LockAxis);
    BIND(LockPosition);

    registerHandler("ClearAllErrors",
        H([this](TransactionContext& c, const Method& m){ onClearAll(c, m); }));
    registerHandler("StopAllDaemons",
        H([this](TransactionContext& c, const Method& m){ onStopAllDaemons(c, m); }));

#undef BIND
}

// ---- session ----------------------------------------------------------------

void Simulator::onStartSession(TransactionContext&, const Method&) {
    std::lock_guard<std::mutex> lk(stateMu_);
    // Spec 6.3.1.1 defaults for report format.
    ptMeasReportFormat_ = {"X", "Y", "Z"};
    // Spec 6.4 defaults re-established at StartSession.
    props_["Part.Temperature"]     = 20.0;
    props_["Part.XpanCoefficient"] = 0.0;
    props_["Part.Approach"]        = 0.0;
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

void Simulator::onStopDaemon(TransactionContext&, const Method&) {
    // Intentionally no-op.
    // Reason: implementing StopDaemon(..) correctly requires daemon lifecycle
    // management (creation, registry, cancellation) that does not exist in the
    // current single-threaded session architecture.
}

void Simulator::onAbortE(TransactionContext&, const Method&) {
    // Intentionally no-op.
    // Reason: implementing AbortE() per spec requires preemption/cancellation of
    // in-flight commands and pending-queue control. The current architecture
    // executes handlers synchronously on one reader thread and has no
    // cancellable command queue.
}

void Simulator::onGetErrorInfo(TransactionContext& ctx, const Method& m) {
    if (m.args.size() != 1) {
        ctx.sendError(error_codes::IncorrectArguments, m.name);
        return;
    }
    auto* n = std::get_if<NumberArg>(&m.args[0]);
    if (!n) {
        ctx.sendError(error_codes::BadArgument, m.name);
        return;
    }
    std::uint16_t code = 0;
    try {
        code = static_cast<std::uint16_t>(std::stoul(n->text));
    } catch (...) {
        ctx.sendError(error_codes::BadArgument, m.name);
        return;
    }

    // Respond in Method form so the text can be a quoted string argument
    // (Property::args only holds NumberArg and cannot carry strings).
    Method reply;
    reply.name = m.name;
    reply.args.push_back(NumberArg{std::to_string(code)});
    const std::string_view txt = errorText(code);
    if (!txt.empty())
        reply.args.push_back(StringArg{std::string(txt)});
    ctx.sendDataMethod(reply);
}

bool Simulator::getPropValue(const std::string& name, double& out) const {
    std::string key = name;
    // Base property without explicit sub-property maps to .Act (spec 6.3.6/6.3.7).
    if (props_.find(key) == props_.end()) {
        const std::string act = key + ".Act";
        auto itAct = props_.find(act);
        if (itAct != props_.end()) {
            out = itAct->second;
            return true;
        }
    }
    auto it = props_.find(key);
    if (it == props_.end()) return false;
    out = it->second;
    return true;
}

bool Simulator::setPropValue(const std::string& name, double value,
                             bool& clampedToRange) {
    clampedToRange = false;
    std::string key = name;
    if (props_.find(key) == props_.end()) {
        const std::string act = key + ".Act";
        if (props_.find(act) != props_.end()) key = act;
    }
    auto it = props_.find(key);
    if (it == props_.end()) return false;

    // Read-only sub properties.
    if (hasSuffix(key, ".Min") || hasSuffix(key, ".Max") ||
        hasSuffix(key, ".Def")) {
        return false;
    }

    // Clamp against Min/Max if available (spec 6.3.6 / 6.3.7).
    std::string base = key;
    if (hasSuffix(base, ".Act")) base.resize(base.size() - 4);
    const auto itMin = props_.find(base + ".Min");
    const auto itMax = props_.find(base + ".Max");
    if (itMin != props_.end() && value < itMin->second) {
        value = itMin->second;
        clampedToRange = true;
    }
    if (itMax != props_.end() && value > itMax->second) {
        value = itMax->second;
        clampedToRange = true;
    }
    it->second = value;
    return true;
}

std::vector<std::pair<std::string, std::string>>
Simulator::enumPropChildren(const std::string& node, bool recursive) const {
    std::set<std::pair<std::string, std::string>> out;
    const std::string prefix = node.empty() ? std::string{} : (node + ".");

    for (const auto& kv : props_) {
        const std::string& k = kv.first;
        if (!prefix.empty() && !hasPrefix(k, prefix)) continue;

        const std::string rel = prefix.empty() ? k : k.substr(prefix.size());
        if (rel.empty()) continue;

        const auto dot = rel.find('.');
        if (!recursive) {
            if (dot == std::string::npos) {
                out.insert({rel, "Number"});
            } else {
                out.insert({rel.substr(0, dot), "Property"});
            }
            continue;
        }

        if (dot == std::string::npos) {
            out.insert({rel, "Number"});
        } else {
            std::string accum;
            std::size_t pos = 0;
            while (true) {
                const auto next = rel.find('.', pos);
                if (next == std::string::npos) {
                    const std::string leaf = rel;
                    out.insert({leaf, "Number"});
                    break;
                }
                accum = rel.substr(0, next);
                out.insert({accum, "Property"});
                pos = next + 1;
            }
        }
    }

    return {out.begin(), out.end()};
}

void Simulator::onGetProp(TransactionContext& ctx, const Method& m) {
    if (m.args.empty()) {
        ctx.sendError(error_codes::IncorrectArguments, m.name);
        return;
    }

    std::vector<Property> out;
    std::lock_guard<std::mutex> lk(stateMu_);
    for (const auto& arg : m.args) {
        auto* sp = std::get_if<std::shared_ptr<Property>>(&arg);
        if (!sp || !*sp) {
            ctx.sendError(error_codes::BadProperty, m.name);
            return;
        }
        double value = 0.0;
        if (!getPropValue((*sp)->name, value)) {
            ctx.sendError(error_codes::BadProperty, m.name);
            return;
        }
        Property p;
        p.name = (*sp)->name;
        p.args = { numFrom(value) };
        out.push_back(std::move(p));
    }
    ctx.sendData(out);
}

void Simulator::onGetPropE(TransactionContext&, const Method&) {
    // Intentionally no-op.
    // Reason: GetPropE(..) is defined as fast-queue behavior. Supporting this
    // correctly requires dual-queue scheduling (normal + high priority), which
    // the current architecture does not provide.
}

void Simulator::onSetProp(TransactionContext& ctx, const Method& m) {
    if (m.args.empty()) {
        ctx.sendError(error_codes::IncorrectArguments, m.name);
        return;
    }

    std::lock_guard<std::mutex> lk(stateMu_);
    for (const auto& arg : m.args) {
        auto* sp = std::get_if<std::shared_ptr<Property>>(&arg);
        if (!sp || !*sp || (*sp)->args.size() != 1) {
            ctx.sendError(error_codes::BadProperty, m.name);
            return;
        }

        const double requested = numToDouble((*sp)->args[0]);
        bool clamped = false;
        if (!setPropValue((*sp)->name, requested, clamped)) {
            ctx.sendError(error_codes::BadProperty, m.name);
            return;
        }
        if (clamped) {
            ctx.sendError(error_codes::ArgumentOutOfRange, m.name);
        }
    }
}

void Simulator::onEnumProp(TransactionContext& ctx, const Method& m) {
    if (m.args.size() != 1) {
        ctx.sendError(error_codes::IncorrectArguments, m.name);
        return;
    }
    auto* sp = std::get_if<std::shared_ptr<Property>>(&m.args[0]);
    if (!sp || !*sp) {
        ctx.sendError(error_codes::BadProperty, m.name);
        return;
    }

    // Design question:
    // Should EnumProp return type labels as strings exactly per spec
    // ("Number"/"Property") in a PropData-like payload, or is numeric
    // encoding acceptable for this simulator?
    std::lock_guard<std::mutex> lk(stateMu_);
    const auto items = enumPropChildren((*sp)->name, false);
    for (const auto& item : items) {
        Property p;
        p.name = item.first;
        // In this simulator Property can only carry NumberArg, so map type text
        // to 0/1 to keep wire format valid while preserving semantics.
        p.args = { NumberArg{ item.second == "Property" ? "1" : "0" } };
        ctx.sendData({p});
    }
}

void Simulator::onEnumAllProp(TransactionContext& ctx, const Method& m) {
    if (m.args.size() != 1) {
        ctx.sendError(error_codes::IncorrectArguments, m.name);
        return;
    }
    auto* sp = std::get_if<std::shared_ptr<Property>>(&m.args[0]);
    if (!sp || !*sp) {
        ctx.sendError(error_codes::BadProperty, m.name);
        return;
    }

    // Design question:
    // Should this enumerate only currently active tool/part scopes, or all
    // persisted property scopes? Current implementation enumerates all keys in
    // the local property store.
    std::lock_guard<std::mutex> lk(stateMu_);
    const auto items = enumPropChildren((*sp)->name, true);
    for (const auto& item : items) {
        Property p;
        p.name = item.first;
        p.args = { NumberArg{ item.second == "Property" ? "1" : "0" } };
        ctx.sendData({p});
    }
}

void Simulator::onOnPtMeasReport(TransactionContext& ctx, const Method& m) {
    if (m.args.empty()) {
        ctx.sendError(error_codes::IncorrectArguments, m.name);
        return;
    }
    std::vector<std::string> fmt;
    for (const auto& a : m.args) {
        auto* sp = std::get_if<std::shared_ptr<Property>>(&a);
        if (!sp || !*sp) {
            ctx.sendError(error_codes::BadProperty, m.name);
            return;
        }
        fmt.push_back((*sp)->name);
    }
    std::lock_guard<std::mutex> lk(stateMu_);
    ptMeasReportFormat_ = std::move(fmt);
}

void Simulator::onOnMoveReportE(TransactionContext&, const Method&) {
    // Intentionally no-op.
    // Reason: this method creates a daemon that asynchronously pushes event
    // reports. The current architecture has no daemon scheduler or fast queue.
}

void Simulator::onGetErrStatusE(TransactionContext& ctx, const Method&) {
    std::lock_guard<std::mutex> lk(stateMu_);
    Property p;
    p.name = "ErrStatus";
    p.args = { NumberArg{ inErrorState_ ? "1" : "0" } };
    ctx.sendData({p});
}

void Simulator::onGetXtdErrStatus(TransactionContext& ctx, const Method&) {
    std::lock_guard<std::mutex> lk(stateMu_);
    Property p1; p1.name = "IsHomed";       p1.args = { NumberArg{ homed_ ? "1" : "0" } };
    Property p2; p2.name = "IsUserEnabled"; p2.args = { NumberArg{ userEnabled_ ? "1" : "0" } };
    ctx.sendData({p1});
    ctx.sendData({p2});
}

void Simulator::onTool(TransactionContext&, const Method&) {
    // Pointer-style method in the object model. No runtime side effect needed
    // for this simulator command layer.
}

void Simulator::onFindTool(TransactionContext& ctx, const Method& m) {
    if (m.args.size() != 1) {
        ctx.sendError(error_codes::IncorrectArguments, m.name);
        return;
    }
    std::string name;
    if (auto* s = std::get_if<StringArg>(&m.args[0])) name = s->value;
    else if (auto* n = std::get_if<NameArg>(&m.args[0])) name = n->name;
    else {
        ctx.sendError(error_codes::BadArgument, m.name);
        return;
    }
    std::lock_guard<std::mutex> lk(stateMu_);
    if (!containsString(toolNames_, name)) {
        foundTool_ = "UnDefTool";
        ctx.sendError(error_codes::ToolNotFound, m.name);
        return;
    }
    foundTool_ = std::move(name);
}

void Simulator::onFoundTool(TransactionContext& ctx, const Method& m) {
    std::lock_guard<std::mutex> lk(stateMu_);
    if (foundTool_ == "UnDefTool") {
        ctx.sendError(error_codes::ToolNotDefined, m.name);
    }
}

void Simulator::onChangeTool(TransactionContext& ctx, const Method& m) {
    if (m.args.size() != 1) {
        ctx.sendError(error_codes::IncorrectArguments, m.name);
        return;
    }
    std::string name;
    if (auto* s = std::get_if<StringArg>(&m.args[0])) name = s->value;
    else if (auto* n = std::get_if<NameArg>(&m.args[0])) name = n->name;
    else {
        ctx.sendError(error_codes::BadArgument, m.name);
        return;
    }
    std::lock_guard<std::mutex> lk(stateMu_);
    if (!containsString(toolNames_, name)) {
        ctx.sendError(error_codes::ToolNotFound, m.name);
        return;
    }
    activeTool_ = std::move(name);
}

void Simulator::onSetTool(TransactionContext& ctx, const Method& m) {
    onChangeTool(ctx, m);
}

void Simulator::onAlignTool(TransactionContext& ctx, const Method& m) {
    // The current machine class (Fixed_Cartesian) has no articulated head,
    // so tool alignment is not supported.
    ctx.sendError(error_codes::UnsupportedCommand, m.name);
}

void Simulator::onGoToPar(TransactionContext&, const Method&) {
    // Pointer-style method for parameter block access.
}

void Simulator::onPtMeasPar(TransactionContext&, const Method&) {
    // Pointer-style method for parameter block access.
}

void Simulator::onEnumTools(TransactionContext& ctx, const Method&) {
    std::lock_guard<std::mutex> lk(stateMu_);
    for (const auto& t : toolNames_) {
        Property p;
        p.name = t;
        ctx.sendData({p});
    }
}

void Simulator::onQ(TransactionContext& ctx, const Method& m) {
    ctx.sendError(error_codes::BadArgument, m.name);
}

void Simulator::onER(TransactionContext& ctx, const Method& m) {
    ctx.sendError(error_codes::BadArgument, m.name);
}

void Simulator::onGetChangeToolAction(TransactionContext& ctx, const Method& m) {
    if (m.args.size() != 1) {
        ctx.sendError(error_codes::IncorrectArguments, m.name);
        return;
    }

    // Design question:
    // Should this simulator model MoveAuto/MoveMan paths and non-zero offsets,
    // or always return Switch with zero offset?
    Property p;
    p.name = "ChangeToolAction";
    // 0 means Switch in this simulator encoding.
    p.args = { NumberArg{"0"}, NumberArg{"0"}, NumberArg{"0"}, NumberArg{"0"} };
    ctx.sendData({p});
}

void Simulator::onEnumToolCollection(TransactionContext& ctx, const Method&) {
    // Design question:
    // Which ToolCollection hierarchy should be exposed by default?
    // Current simulator exposes a flat root collection only.
    Property p;
    p.name = ".";
    p.args = { NumberArg{"1"} }; // 1 means Collection in this simulator encoding.
    ctx.sendData({p});
}

void Simulator::onEnumAllToolCollections(TransactionContext& ctx, const Method&) {
    // Design question:
    // Should repeated tool names across different collections map to shared or
    // independent tool data instances?
    Property p;
    p.name = ".";
    p.args = { NumberArg{"1"} };
    ctx.sendData({p});
}

void Simulator::onOpenToolCollection(TransactionContext&, const Method&) {
    // Design question:
    // Should OpenToolCollection filter EnumTools/ChangeTool visibility by path,
    // or remain permissive across all tools as now?
}

void Simulator::onIJKAct(TransactionContext& ctx, const Method&) {
    Property p;
    p.name = "IJKAct";
    p.args = { NumberArg{"2"} }; // 2: IJK is nominal vector.
    ctx.sendData({p});
}

void Simulator::onPtMeasSelfCenter(TransactionContext& ctx, const Method& m) {
    std::lock_guard<std::mutex> lk(stateMu_);
    ptMeasImpl(ctx, m);
}

void Simulator::onPtMeasSelfCenterLocked(TransactionContext& ctx,
                                         const Method& m) {
    std::lock_guard<std::mutex> lk(stateMu_);
    ptMeasImpl(ctx, m);
}

void Simulator::onReadAllTemperatures(TransactionContext& ctx, const Method&) {
    // Design question:
    // Which concrete sensor identifiers should be exposed and persisted?
    // Current simulator returns unnamed numeric channels only.
    Property p1;
    p1.name = "Temperature0";
    p1.args = { NumberArg{"23.0"} };
    Property p2;
    p2.name = "Temperature1";
    p2.args = { NumberArg{"23.2"} };
    ctx.sendData({p1});
    ctx.sendData({p2});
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
        else if (n == "R") out.args = { numFrom(rotaryR_) };
        else if (n == "IJK") out.args = { numFrom(ijk_[0]), numFrom(ijk_[1]), numFrom(ijk_[2]) };
        else if (n == "Tool.A" || n == "Tool.B" || n == "Tool.C") out.args = { numFrom(0.0) };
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
    const bool hasXYZ = findProperty(m, "X") || findProperty(m, "Y") || findProperty(m, "Z");
    const bool hasIJK = findProperty(m, "IJK") != nullptr;
    if (positionLocked_ && hasXYZ) {
        ctx.sendError(error_codes::BadLockCombinations, m.name);
        return;
    }
    if (axisLocked_ && hasIJK) {
        ctx.sendError(error_codes::BadLockCombinations, m.name);
        return;
    }
    if (auto* px = findProperty(m, "X"); px && !px->args.empty())
        position_[0] = numToDouble(px->args[0]);
    if (auto* py = findProperty(m, "Y"); py && !py->args.empty())
        position_[1] = numToDouble(py->args[0]);
    if (auto* pz = findProperty(m, "Z"); pz && !pz->args.empty())
        position_[2] = numToDouble(pz->args[0]);
    if (auto* pr = findProperty(m, "R"); pr && !pr->args.empty())
        rotaryR_ = numToDouble(pr->args[0]);
    if (auto* pijk = findProperty(m, "IJK"); pijk && pijk->args.size() == 3) {
        ijk_[0] = numToDouble(pijk->args[0]);
        ijk_[1] = numToDouble(pijk->args[1]);
        ijk_[2] = numToDouble(pijk->args[2]);
    }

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

// Called with stateMu_ held. Shared by onPtMeas / onPtMeasSelfCenter /
// onPtMeasSelfCenterLocked — never acquires stateMu_ itself.
void Simulator::ptMeasImpl(TransactionContext& ctx, const Method& m) {
    if (positionLocked_) {
        ctx.sendError(error_codes::BadLockCombinations, m.name);
        return;
    }
    if (auto* px = findProperty(m, "X"); px && !px->args.empty())
        position_[0] = numToDouble(px->args[0]);
    if (auto* py = findProperty(m, "Y"); py && !py->args.empty())
        position_[1] = numToDouble(py->args[0]);
    if (auto* pz = findProperty(m, "Z"); pz && !pz->args.empty())
        position_[2] = numToDouble(pz->args[0]);

    std::vector<Property> report;
    for (const auto& f : ptMeasReportFormat_) {
        Property p;
        p.name = f;
        if (f == "X") p.args = { numFrom(position_[0]) };
        else if (f == "Y") p.args = { numFrom(position_[1]) };
        else if (f == "Z") p.args = { numFrom(position_[2]) };
        else if (f == "IJK") p.args = { NumberArg{"0"}, NumberArg{"0"}, NumberArg{"1"} };
        else if (f == "IJKAct") p.args = { NumberArg{"2"} };
        else if (f == "Q") p.args = { NumberArg{"0"} };
        else if (f == "ER") p.args = { NumberArg{"0"} };
        else if (f == "R") p.args = { NumberArg{"0"} };
        else if (f == "Tool.Alignment") p.args = { NumberArg{"0"}, NumberArg{"0"}, NumberArg{"1"} };
        else p.args = { NumberArg{"0"} };
        report.push_back(std::move(p));
    }
    if (report.empty()) {
        Property X; X.name = "X"; X.args = { numFrom(position_[0]) };
        Property Y; Y.name = "Y"; Y.args = { numFrom(position_[1]) };
        Property Z; Z.name = "Z"; Z.args = { numFrom(position_[2]) };
        report = {X, Y, Z};
    }
    ctx.sendData(report);
}

void Simulator::onPtMeas(TransactionContext& ctx, const Method& m) {
    std::lock_guard<std::mutex> lk(stateMu_);
    ptMeasImpl(ctx, m);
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
    if (v[3] < 0.0 || v[3] > 180.0) {
        ctx.sendError(error_codes::ThetaOutOfRange, m.name);
        return;
    }
    std::lock_guard<std::mutex> lk(stateMu_);
    csys_[std::move(name)] = v;
}

void Simulator::onGetCsyTransformation(TransactionContext& ctx, const Method& m) {
    if (m.args.size() != 1) {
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
    auto it = csys_.find(name);
    if (it == csys_.end()) {
        ctx.sendError(error_codes::BadArgument, m.name);
        return;
    }
    Property p;
    p.name = "GetCsyTransformation";
    p.args = { numFrom(it->second[0]), numFrom(it->second[1]), numFrom(it->second[2]),
               numFrom(it->second[3]), numFrom(it->second[4]), numFrom(it->second[5]) };
    ctx.sendData({p});
}

void Simulator::onX(TransactionContext& ctx, const Method& m) {
    std::lock_guard<std::mutex> lk(stateMu_);
    if (m.args.empty()) {
        Property p; p.name = "X"; p.args = { numFrom(position_[0]) };
        ctx.sendData({p});
        return;
    }
    if (m.args.size() != 1) {
        ctx.sendError(error_codes::BadArgument, m.name);
        return;
    }
    auto* n = std::get_if<NumberArg>(&m.args[0]);
    if (!n) {
        ctx.sendError(error_codes::BadArgument, m.name);
        return;
    }
    position_[0] = numToDouble(*n);
}

void Simulator::onY(TransactionContext& ctx, const Method& m) {
    std::lock_guard<std::mutex> lk(stateMu_);
    if (m.args.empty()) {
        Property p; p.name = "Y"; p.args = { numFrom(position_[1]) };
        ctx.sendData({p});
        return;
    }
    if (m.args.size() != 1) {
        ctx.sendError(error_codes::BadArgument, m.name);
        return;
    }
    auto* n = std::get_if<NumberArg>(&m.args[0]);
    if (!n) {
        ctx.sendError(error_codes::BadArgument, m.name);
        return;
    }
    position_[1] = numToDouble(*n);
}

void Simulator::onZ(TransactionContext& ctx, const Method& m) {
    std::lock_guard<std::mutex> lk(stateMu_);
    if (m.args.empty()) {
        Property p; p.name = "Z"; p.args = { numFrom(position_[2]) };
        ctx.sendData({p});
        return;
    }
    if (m.args.size() != 1) {
        ctx.sendError(error_codes::BadArgument, m.name);
        return;
    }
    auto* n = std::get_if<NumberArg>(&m.args[0]);
    if (!n) {
        ctx.sendError(error_codes::BadArgument, m.name);
        return;
    }
    position_[2] = numToDouble(*n);
}

void Simulator::onIJK(TransactionContext& ctx, const Method& m) {
    std::lock_guard<std::mutex> lk(stateMu_);
    if (m.args.empty()) {
        Property p; p.name = "IJK";
        p.args = { numFrom(ijk_[0]), numFrom(ijk_[1]), numFrom(ijk_[2]) };
        ctx.sendData({p});
        return;
    }
    if (m.args.size() != 3) {
        ctx.sendError(error_codes::BadArgument, m.name);
        return;
    }
    auto* nx = std::get_if<NumberArg>(&m.args[0]);
    auto* ny = std::get_if<NumberArg>(&m.args[1]);
    auto* nz = std::get_if<NumberArg>(&m.args[2]);
    if (!nx || !ny || !nz) {
        ctx.sendError(error_codes::BadArgument, m.name);
        return;
    }
    const double i = numToDouble(*nx);
    const double j = numToDouble(*ny);
    const double k = numToDouble(*nz);
    const double norm = std::sqrt(i * i + j * j + k * k);
    if (norm <= 0.0) {
        ctx.sendError(error_codes::VectorHasNoNorm, m.name);
        return;
    }
    ijk_[0] = i / norm;
    ijk_[1] = j / norm;
    ijk_[2] = k / norm;
}

void Simulator::onR(TransactionContext& ctx, const Method& m) {
    std::lock_guard<std::mutex> lk(stateMu_);
    if (m.args.empty()) {
        Property p; p.name = "R"; p.args = { numFrom(rotaryR_) };
        ctx.sendData({p});
        return;
    }
    if (m.args.size() != 1) {
        ctx.sendError(error_codes::BadArgument, m.name);
        return;
    }
    auto* n = std::get_if<NumberArg>(&m.args[0]);
    if (!n) {
        ctx.sendError(error_codes::BadArgument, m.name);
        return;
    }
    rotaryR_ = numToDouble(*n);
}

void Simulator::onSaveActiveCoordSystem(TransactionContext& ctx, const Method& m) {
    if (m.args.size() != 1) {
        ctx.sendError(error_codes::BadArgument, m.name);
        return;
    }
    std::string saveName;
    if (auto* sa = std::get_if<StringArg>(&m.args[0])) saveName = sa->value;
    else if (auto* na = std::get_if<NameArg>(&m.args[0])) saveName = na->name;
    else {
        ctx.sendError(error_codes::BadArgument, m.name);
        return;
    }

    std::lock_guard<std::mutex> lk(stateMu_);
    auto it = csys_.find("PartCsy");
    if (it == csys_.end()) {
        ctx.sendError(error_codes::CoordSystemNotFound, m.name);
        return;
    }
    namedPartCsys_[saveName] = it->second;
}

void Simulator::onLoadCoordSystem(TransactionContext& ctx, const Method& m) {
    if (m.args.size() != 1) {
        ctx.sendError(error_codes::BadArgument, m.name);
        return;
    }
    std::string name;
    if (auto* sa = std::get_if<StringArg>(&m.args[0])) name = sa->value;
    else if (auto* na = std::get_if<NameArg>(&m.args[0])) name = na->name;
    else {
        ctx.sendError(error_codes::BadArgument, m.name);
        return;
    }

    std::lock_guard<std::mutex> lk(stateMu_);
    auto it = namedPartCsys_.find(name);
    if (it == namedPartCsys_.end()) {
        ctx.sendError(error_codes::CoordSystemNotFound, m.name);
        return;
    }
    csys_["PartCsy"] = it->second;
}

void Simulator::onDeleteCoordSystem(TransactionContext& ctx, const Method& m) {
    if (m.args.size() != 1) {
        ctx.sendError(error_codes::BadArgument, m.name);
        return;
    }
    std::string name;
    if (auto* sa = std::get_if<StringArg>(&m.args[0])) name = sa->value;
    else if (auto* na = std::get_if<NameArg>(&m.args[0])) name = na->name;
    else {
        ctx.sendError(error_codes::BadArgument, m.name);
        return;
    }

    std::lock_guard<std::mutex> lk(stateMu_);
    if (namedPartCsys_.erase(name) == 0) {
        ctx.sendError(error_codes::CoordSystemNotFound, m.name);
    }
}

void Simulator::onEnumCoordSystems(TransactionContext& ctx, const Method&) {
    std::lock_guard<std::mutex> lk(stateMu_);
    for (const auto& kv : namedPartCsys_) {
        Property p;
        p.name = kv.first;
        ctx.sendData({p});
    }
}

void Simulator::onGetNamedCsyTransformation(TransactionContext& ctx,
                                            const Method& m) {
    if (m.args.size() != 1) {
        ctx.sendError(error_codes::BadArgument, m.name);
        return;
    }
    std::string name;
    if (auto* sa = std::get_if<StringArg>(&m.args[0])) name = sa->value;
    else if (auto* na = std::get_if<NameArg>(&m.args[0])) name = na->name;
    else {
        ctx.sendError(error_codes::BadArgument, m.name);
        return;
    }

    std::lock_guard<std::mutex> lk(stateMu_);
    auto it = namedPartCsys_.find(name);
    if (it == namedPartCsys_.end()) {
        ctx.sendError(error_codes::CoordSystemNotFound, m.name);
        return;
    }
    Property p;
    p.name = "GetNamedCsyTransformation";
    p.args = { numFrom(it->second[0]), numFrom(it->second[1]), numFrom(it->second[2]),
               numFrom(it->second[3]), numFrom(it->second[4]), numFrom(it->second[5]) };
    ctx.sendData({p});
}

void Simulator::onSaveNamedCsyTransformation(TransactionContext& ctx,
                                             const Method& m) {
    if (m.args.size() != 7) {
        ctx.sendError(error_codes::IncorrectArguments, m.name);
        return;
    }
    std::string name;
    if (auto* sa = std::get_if<StringArg>(&m.args[0])) name = sa->value;
    else if (auto* na = std::get_if<NameArg>(&m.args[0])) name = na->name;
    else {
        ctx.sendError(error_codes::BadArgument, m.name);
        return;
    }
    std::array<double, 6> v{};
    for (int i = 0; i < 6; ++i) {
        auto* n = std::get_if<NumberArg>(&m.args[i + 1]);
        if (!n) {
            ctx.sendError(error_codes::BadArgument, m.name);
            return;
        }
        v[i] = numToDouble(*n);
    }
    if (v[3] < 0.0 || v[3] > 180.0) {
        ctx.sendError(error_codes::ThetaOutOfRange, m.name);
        return;
    }
    std::lock_guard<std::mutex> lk(stateMu_);
    namedPartCsys_[name] = v;
}

// ---------------------------------------------------------------------------
// 6.4  Part Methods
// These are accessible via GetProp/SetProp too, but the spec also allows
// direct invocation as named commands.
// ---------------------------------------------------------------------------

// Temperature() -> Data(Temperature(<val>))
// Temperature(<val>) -> Done (set)
void Simulator::onTemperature(TransactionContext& ctx, const Method& m) {
    std::lock_guard<std::mutex> lk(stateMu_);
    if (m.args.empty()) {
        // Get
        ctx.sendData(m.name, {{"Temperature", numFrom(props_["Part.Temperature"])}});
    } else {
        // Set
        if (auto* sp = std::get_if<std::shared_ptr<Property>>(&m.args[0])) {
            if (*sp && !(*sp)->args.empty()) {
                if (auto* n = std::get_if<NumberArg>(&(*sp)->args[0])) {
                    props_["Part.Temperature"] = numToDouble(*n);
                }
            }
        }
        ctx.sendDone(m.name);
    }
}

// XpanCoefficient() -> Data; XpanCoefficient(<val>) -> Done
void Simulator::onXpanCoefficient(TransactionContext& ctx, const Method& m) {
    std::lock_guard<std::mutex> lk(stateMu_);
    if (m.args.empty()) {
        ctx.sendData(m.name, {{"XpanCoefficient", numFrom(props_["Part.XpanCoefficient"])}});
    } else {
        if (auto* sp = std::get_if<std::shared_ptr<Property>>(&m.args[0])) {
            if (*sp && !(*sp)->args.empty()) {
                if (auto* n = std::get_if<NumberArg>(&(*sp)->args[0])) {
                    props_["Part.XpanCoefficient"] = numToDouble(*n);
                }
            }
        }
        ctx.sendDone(m.name);
    }
}

// Approach() -> Data; Approach(<val>) -> Done
void Simulator::onApproach(TransactionContext& ctx, const Method& m) {
    std::lock_guard<std::mutex> lk(stateMu_);
    if (m.args.empty()) {
        ctx.sendData(m.name, {{"Approach", numFrom(props_["Part.Approach"])}});
    } else {
        if (auto* sp = std::get_if<std::shared_ptr<Property>>(&m.args[0])) {
            if (*sp && !(*sp)->args.empty()) {
                if (auto* n = std::get_if<NumberArg>(&(*sp)->args[0])) {
                    props_["Part.Approach"] = numToDouble(*n);
                }
            }
        }
        ctx.sendDone(m.name);
    }
}

// ---------------------------------------------------------------------------
// 6.3.5  Tool Methods – per-instance setter/getter for ScanPar block
// GoToPar() and PtMeasPar() are already registered; ScanPar and ReQualify
// are the remaining tool instance methods (spec 6.3.5.3 / 6.3.5.4).
// ---------------------------------------------------------------------------

// ScanPar() / ScanPar(<...>) – mirror GoToPar pattern (no-op setter, getter
// returns current props).
void Simulator::onScanPar(TransactionContext& ctx, const Method& m) {
    // Delegate to the same property-based mechanism as GoToPar/PtMeasPar.
    // If no args → return Act values for the ScanPar block.
    std::lock_guard<std::mutex> lk(stateMu_);
    if (m.args.empty()) {
        std::vector<std::pair<std::string, NumberArg>> data;
        const std::string prefix = "Tool.ScanPar.";
        for (const auto& kv : props_) {
            if (hasPrefix(kv.first, prefix) && hasSuffix(kv.first, ".Act")) {
                std::string short_name = kv.first.substr(prefix.size());
                short_name = short_name.substr(0, short_name.size() - 4); // strip ".Act"
                data.push_back({short_name, numFrom(kv.second)});
            }
        }
        if (!data.empty()) {
            ctx.sendData(m.name, data);
        }
    }
    // Setter: silently accept (values would be applied via SetProp for full
    // compliance; storing here is a design decision for the implementer).
    ctx.sendDone(m.name);
}

// ReQualify() – triggers re-qualification of the active tool.
// The simulator marks the tool as "qualified" (no physical action).
void Simulator::onReQualify(TransactionContext& ctx, const Method& m) {
    // No physical tool; just acknowledge.
    ctx.sendDone(m.name);
}

// ---------------------------------------------------------------------------
// Chapter 11  Scanning
// None of these commands can be realistically simulated without a path
// planner and surface model.  All return error 0501 (NotImplemented) so
// clients see a meaningful response rather than a timeout.
// ---------------------------------------------------------------------------

static void scanningNotImplemented(TransactionContext& ctx, const Method& m) {
    // error_codes::NotImplemented = 0501 per Errors.hpp
    ctx.sendError(error_codes::UnsupportedCommand, m.name);
}

void Simulator::onScanOnCircle          (TransactionContext& c, const Method& m) { scanningNotImplemented(c, m); }
void Simulator::onScanOnCircleHint      (TransactionContext& c, const Method& m) { scanningNotImplemented(c, m); }
void Simulator::onScanOnLine            (TransactionContext& c, const Method& m) { scanningNotImplemented(c, m); }
void Simulator::onScanOnLineHint        (TransactionContext& c, const Method& m) { scanningNotImplemented(c, m); }
void Simulator::onScanOnCurve           (TransactionContext& c, const Method& m) { scanningNotImplemented(c, m); }
void Simulator::onScanOnCurveDensity    (TransactionContext& c, const Method& m) { scanningNotImplemented(c, m); }
void Simulator::onScanOnCurveHint       (TransactionContext& c, const Method& m) { scanningNotImplemented(c, m); }
void Simulator::onScanOnHelix           (TransactionContext& c, const Method& m) { scanningNotImplemented(c, m); }
void Simulator::onScanUnknown           (TransactionContext& c, const Method& m) { scanningNotImplemented(c, m); }
void Simulator::onScanInPlane           (TransactionContext& c, const Method& m) { scanningNotImplemented(c, m); }
void Simulator::onScanInPlaneEndIsSphere(TransactionContext& c, const Method& m) { scanningNotImplemented(c, m); }
void Simulator::onScanInPlaneEndIsPlane (TransactionContext& c, const Method& m) { scanningNotImplemented(c, m); }
void Simulator::onScanInCylEndIsSphere  (TransactionContext& c, const Method& m) { scanningNotImplemented(c, m); }
void Simulator::onScanInCylEndIsPlane   (TransactionContext& c, const Method& m) { scanningNotImplemented(c, m); }
void Simulator::onScanInCylEndIsCyl     (TransactionContext& c, const Method& m) { scanningNotImplemented(c, m); }
void Simulator::onScanAxialLine         (TransactionContext& c, const Method& m) { scanningNotImplemented(c, m); }
void Simulator::onScanAxialLineHint     (TransactionContext& c, const Method& m) { scanningNotImplemented(c, m); }
void Simulator::onScanAxialLineEndIsSphere(TransactionContext& c, const Method& m) { scanningNotImplemented(c, m); }
void Simulator::onScanAxialLineEndIsPlane(TransactionContext& c, const Method& m) { scanningNotImplemented(c, m); }
void Simulator::onScanAxialLineEndIsCyl (TransactionContext& c, const Method& m) { scanningNotImplemented(c, m); }
void Simulator::onScanRadialLine        (TransactionContext& c, const Method& m) { scanningNotImplemented(c, m); }
void Simulator::onScanRadialLineHint    (TransactionContext& c, const Method& m) { scanningNotImplemented(c, m); }
void Simulator::onScanRadialLineEndIsSphere(TransactionContext& c, const Method& m) { scanningNotImplemented(c, m); }
void Simulator::onScanRadialLineEndIsPlane(TransactionContext& c, const Method& m) { scanningNotImplemented(c, m); }
void Simulator::onScanRadialLineEndIsCyl(TransactionContext& c, const Method& m) { scanningNotImplemented(c, m); }
void Simulator::onScanSphericalSelfCenter(TransactionContext& c, const Method& m){ scanningNotImplemented(c, m); }

// OnScanReport – set the report format for scan results (analogous to
// OnPtMeasReport).  No scanning implemented → just acknowledge.
void Simulator::onOnScanReport(TransactionContext& ctx, const Method& m) {
    ctx.sendDone(m.name);
}

// ---------------------------------------------------------------------------
// Chapter 12  Rotary Table
// ---------------------------------------------------------------------------

// AlignPart() – physically aligns the part on the rotary table.
// The simulator has no physical actuator; acknowledge without motion.
void Simulator::onAlignPart(TransactionContext& ctx, const Method& m) {
    // Design note: a real implementation would use the measured vs. nominal
    // centre-line offset stored in props_ / csys_ to calculate a correction
    // angle and command the rotary axis.  For now: no-op acknowledge.
    ctx.sendDone(m.name);
}

// EnableRotaryTableVarCsy(1|0) – enables/disables variable coordinate system
// tracking for the rotary table (spec Ch.12).
void Simulator::onEnableRotaryTableVarCsy(TransactionContext& ctx, const Method& m) {
    if (!m.args.empty()) {
        if (auto* n = std::get_if<NumberArg>(&m.args[0])) {
            std::lock_guard<std::mutex> lk(stateMu_);
            rotaryTableVarCsyEnabled_ = (numToDouble(*n) != 0.0);
        }
    }
    ctx.sendDone(m.name);
}

// ---------------------------------------------------------------------------
// Chapter 13  Form Testers
// ---------------------------------------------------------------------------

// CenterPart() – commands the form tester to centre the part.
// No physical actuator → acknowledge.
void Simulator::onCenterPart(TransactionContext& ctx, const Method& m) {
    ctx.sendDone(m.name);
}

// TiltPart(angle) – tilts the part by the given angle.
void Simulator::onTiltPart(TransactionContext& ctx, const Method& m) {
    ctx.sendDone(m.name);
}

// TiltCenterPart(angle) – tilt then centre.
void Simulator::onTiltCenterPart(TransactionContext& ctx, const Method& m) {
    ctx.sendDone(m.name);
}

// LockAxis(0|1) – locks/unlocks the probe axis.
// When locked, GoTo/PtMeas in the locked direction should return error 0532.
void Simulator::onLockAxis(TransactionContext& ctx, const Method& m) {
    if (!m.args.empty()) {
        if (auto* n = std::get_if<NumberArg>(&m.args[0])) {
            std::lock_guard<std::mutex> lk(stateMu_);
            axisLocked_ = (numToDouble(*n) != 0.0);
        }
    }
    ctx.sendDone(m.name);
}

// LockPosition(0|1) – locks/unlocks the current position.
void Simulator::onLockPosition(TransactionContext& ctx, const Method& m) {
    if (!m.args.empty()) {
        if (auto* n = std::get_if<NumberArg>(&m.args[0])) {
            std::lock_guard<std::mutex> lk(stateMu_);
            positionLocked_ = (numToDouble(*n) != 0.0);
        }
    }
    ctx.sendDone(m.name);
}

} // namespace iplusplusdme
