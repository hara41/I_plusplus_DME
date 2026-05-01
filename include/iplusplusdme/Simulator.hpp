// SPDX-License-Identifier: MIT
// Reference simulator implementing a "Manual Machine w. Tactile Probe" /
// "CNC Machine w. Tactile Probe" subset (spec 5.3 / 6.3).
//
// Implemented commands (v1.7):
//   Server methods (6.3.1):
//     StartSession, EndSession, StopAllDaemons, ClearAllErrors
//   DME methods (6.3.2):
//     GetDMEVersion, GetMachineClass, Home, IsHomed, EnableUser,
//     DisableUser, IsUserEnabled, Get, GoTo, PtMeas
//   Properties (6.3.6 / 6.3.7):
//     GetProp, SetProp, EnumProp, EnumAllProp
//   Coordinate system (6.3.3):
//     SetCoordSystem, GetCoordSystem, SetCsyTransformation
//
// Vendor extensions and the more elaborate Scanning / FormTester / Rotary
// table commands (chapters 11 - 13) are intentionally left as TODOs;
// add handlers in the constructor following the same pattern.
#pragma once

#include "Server.hpp"

#include <array>
#include <map>
#include <mutex>
#include <utility>
#include <string>
#include <vector>

namespace iplusplusdme {

class Simulator : public Server {
public:
    Simulator();

    /// Override the static machine class string returned by GetMachineClass().
    /// Default: "CartCMM_ToolChanger_TouchTrigger_Fixed_Cartesian"
    void setMachineClass(std::string s);

private:
    void registerAll();

    // ---- handlers ----
    void onStartSession (TransactionContext&, const Method&);
    void onEndSession   (TransactionContext&, const Method&);
    void onGetDMEVersion(TransactionContext&, const Method&);
    void onGetMachineClass(TransactionContext&, const Method&);
    void onHome         (TransactionContext&, const Method&);
    void onIsHomed      (TransactionContext&, const Method&);
    void onEnableUser   (TransactionContext&, const Method&);
    void onDisableUser  (TransactionContext&, const Method&);
    void onIsUserEnabled(TransactionContext&, const Method&);
    void onGet          (TransactionContext&, const Method&);
    void onGoTo         (TransactionContext&, const Method&);
    void onPtMeas       (TransactionContext&, const Method&);
    void onClearAll     (TransactionContext&, const Method&);
    void onStopAllDaemons(TransactionContext&, const Method&);
    void onSetCoordSystem(TransactionContext&, const Method&);
    void onGetCoordSystem(TransactionContext&, const Method&);
    void onSetCsyTransformation(TransactionContext&, const Method&);

    // ---- DME Methods (6.3.2) – additional handlers ----
    void onOnPtMeasReport     (TransactionContext&, const Method&);
    void onOnMoveReportE      (TransactionContext&, const Method&);
    void onGetErrStatusE      (TransactionContext&, const Method&);
    void onGetXtdErrStatus    (TransactionContext&, const Method&);
    void onTool               (TransactionContext&, const Method&);
    void onFindTool           (TransactionContext&, const Method&);
    void onFoundTool          (TransactionContext&, const Method&);
    void onChangeTool         (TransactionContext&, const Method&);
    void onSetTool            (TransactionContext&, const Method&);
    void onAlignTool          (TransactionContext&, const Method&);
    void onGoToPar            (TransactionContext&, const Method&);
    void onPtMeasPar          (TransactionContext&, const Method&);
    void onEnumTools          (TransactionContext&, const Method&);
    void onQ                  (TransactionContext&, const Method&);
    void onER                 (TransactionContext&, const Method&);
    void onGetChangeToolAction(TransactionContext&, const Method&);
    void onEnumToolCollection (TransactionContext&, const Method&);
    void onEnumAllToolCollections(TransactionContext&, const Method&);
    void onOpenToolCollection (TransactionContext&, const Method&);
    void onIJKAct             (TransactionContext&, const Method&);
    void onPtMeasSelfCenter   (TransactionContext&, const Method&);
    void onPtMeasSelfCenterLocked(TransactionContext&, const Method&);
    void onReadAllTemperatures(TransactionContext&, const Method&);

    // ---- Server Methods (6.3.1) – additional handlers ----
    void onStopDaemon        (TransactionContext&, const Method&);
    void onAbortE            (TransactionContext&, const Method&);
    void onGetErrorInfo      (TransactionContext&, const Method&);
    void onGetProp           (TransactionContext&, const Method&);
    void onGetPropE          (TransactionContext&, const Method&);
    void onSetProp           (TransactionContext&, const Method&);
    void onEnumProp          (TransactionContext&, const Method&);
    void onEnumAllProp       (TransactionContext&, const Method&);

    // ---- property helpers ----
    // Resolve a dotted property name (e.g. "Tool.PtMeasPar.Speed") to its
    // current numeric value. Returns false when the name is unknown.
    bool getPropValue(const std::string& name, double& out) const;
    // Set a numeric property. Returns false when the name is unknown or
    // the value is read-only.
    bool setPropValue(const std::string& name, double value,
                      bool& clampedToRange);
    // Return direct child names + types of a property node.
    // Type is "Number" or "Property" per spec 6.3.1.12.
    std::vector<std::pair<std::string, std::string>>
        enumPropChildren(const std::string& node, bool recursive) const;

    // ---- machine state ----
    mutable std::mutex          stateMu_;
    std::array<double, 3>       position_{0.0, 0.0, 0.0};       // mm, X Y Z
    bool                        homed_       = false;
    bool                        userEnabled_ = false;
    std::string                 activeCsy_   = "MachineCsy";
    std::map<std::string,
             std::array<double, 6>> csys_;     // 6 = (tx,ty,tz, rx,ry,rz)
    std::string                 machineClass_ =
        "CartCMM_ToolChanger_TouchTrigger_Fixed_Cartesian";

    // Generic numeric property store for Tool.GoToPar / Tool.PtMeasPar etc.
    // Keys are dotted names (e.g. "Tool.PtMeasPar.Speed.Act").
    std::map<std::string, double> props_;

    // Format requested by OnPtMeasReport (spec 6.3.2.6).
    // Stored as property names; default = {"X", "Y", "Z"}.
    std::vector<std::string> ptMeasReportFormat_;

    // Minimal tool state for DME methods in section 6.3.2.
    std::vector<std::string> toolNames_{"RefTool", "NoTool", "Tool1"};
    std::string              activeTool_      = "NoTool";
    std::string              foundTool_       = "UnDefTool";
    std::string              openCollection_  = ".";
    bool                     inErrorState_    = false;
};

} // namespace iplusplusdme
