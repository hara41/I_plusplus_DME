// SPDX-License-Identifier: MIT
// Reference simulator implementing a "Manual Machine w. Tactile Probe" /
// "CNC Machine w. Tactile Probe" subset (spec 5.3 / 6.3).
//
// Implemented commands (v1.7):
//   Server methods (6.3.1):
//     StartSession, EndSession, StopDaemon (no-op), StopAllDaemons,
//     AbortE (no-op), GetErrorInfo, ClearAllErrors,
//     GetProp, GetPropE (no-op), SetProp, EnumProp, EnumAllProp
//   DME methods (6.3.2):
//     GetDMEVersion, GetMachineClass, Home, IsHomed, EnableUser,
//     DisableUser, IsUserEnabled, Get, GoTo, PtMeas,
//     OnPtMeasReport, OnMoveReportE (no-op), GetErrStatusE, GetXtdErrStatus,
//     Tool, FindTool, FoundTool, ChangeTool, SetTool, AlignTool,
//     GoToPar, PtMeasPar, EnumTools, Q, ER, GetChangeToolAction,
//     EnumToolCollection, EnumAllToolCollections, OpenToolCollection,
//     IJKAct, PtMeasSelfCenter, PtMeasSelfCenterLocked, ReadAllTemperatures
//   Coordinate system (6.3.3):
//     SetCoordSystem, GetCoordSystem, SetCsyTransformation, GetCsyTransformation,
//     X, Y, Z, IJK, R,
//     SaveActiveCoordSystem, LoadCoordSystem, DeleteCoordSystem,
//     EnumCoordSystems, GetNamedCsyTransformation, SaveNamedCsyTransformation
//   Part methods (6.4):
//     Temperature, XpanCoefficient, Approach
//   Tool methods (6.3.5):
//     ScanPar, ReQualify
//   Scanning (Ch.11):
//     ScanOnCircle/Hint, ScanOnLine/Hint, ScanOnCurve/Density/Hint,
//     ScanOnHelix, ScanUnknown, ScanInPlane/EndIsSphere/EndIsPlane,
//     ScanInCyl/EndIsSphere/EndIsPlane/EndIsCyl,
//     ScanAxialLine/Hint/EndIsSphere/EndIsPlane/EndIsCyl,
//     ScanRadialLine/Hint/EndIsSphere/EndIsPlane/EndIsCyl,
//     ScanSphericalSelfCenter, OnScanReport
//     (all return UnsupportedCommand 0501 – no path planner available)
//   Rotary Table (Ch.12):
//     AlignPart (no-op), EnableRotaryTableVarCsy
//   Form Tester (Ch.13):
//     CenterPart, TiltPart, TiltCenterPart (no-op),
//     LockAxis, LockPosition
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
    void onGetCsyTransformation(TransactionContext&, const Method&);
    void onX                  (TransactionContext&, const Method&);
    void onY                  (TransactionContext&, const Method&);
    void onZ                  (TransactionContext&, const Method&);
    void onIJK                (TransactionContext&, const Method&);
    void onR                  (TransactionContext&, const Method&);
    void onSaveActiveCoordSystem(TransactionContext&, const Method&);
    void onLoadCoordSystem    (TransactionContext&, const Method&);
    void onDeleteCoordSystem  (TransactionContext&, const Method&);
    void onEnumCoordSystems   (TransactionContext&, const Method&);
    void onGetNamedCsyTransformation(TransactionContext&, const Method&);
    void onSaveNamedCsyTransformation(TransactionContext&, const Method&);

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

    // ---- 6.4 Part Methods ----
    void onTemperature  (TransactionContext&, const Method&);
    void onXpanCoefficient(TransactionContext&, const Method&);
    void onApproach     (TransactionContext&, const Method&);

    // ---- 6.3.5 Tool Methods (GoToPar, PtMeasPar, ScanPar per-instance) ----
    void onScanPar      (TransactionContext&, const Method&);
    void onReQualify    (TransactionContext&, const Method&);

    // ---- Chapter 11 Scanning (all return 0501 NotImplemented) ----
    void onScanOnCircle          (TransactionContext&, const Method&);
    void onScanOnCircleHint      (TransactionContext&, const Method&);
    void onScanOnLine            (TransactionContext&, const Method&);
    void onScanOnLineHint        (TransactionContext&, const Method&);
    void onScanOnCurve           (TransactionContext&, const Method&);
    void onScanOnCurveDensity    (TransactionContext&, const Method&);
    void onScanOnCurveHint       (TransactionContext&, const Method&);
    void onScanOnHelix           (TransactionContext&, const Method&);
    void onScanUnknown           (TransactionContext&, const Method&);
    void onScanInPlane           (TransactionContext&, const Method&);
    void onScanInPlaneEndIsSphere(TransactionContext&, const Method&);
    void onScanInPlaneEndIsPlane (TransactionContext&, const Method&);
    void onScanInCylEndIsSphere  (TransactionContext&, const Method&);
    void onScanInCylEndIsPlane   (TransactionContext&, const Method&);
    void onScanInCylEndIsCyl     (TransactionContext&, const Method&);
    void onScanAxialLine         (TransactionContext&, const Method&);
    void onScanAxialLineHint     (TransactionContext&, const Method&);
    void onScanAxialLineEndIsSphere(TransactionContext&, const Method&);
    void onScanAxialLineEndIsPlane(TransactionContext&, const Method&);
    void onScanAxialLineEndIsCyl (TransactionContext&, const Method&);
    void onScanRadialLine        (TransactionContext&, const Method&);
    void onScanRadialLineHint    (TransactionContext&, const Method&);
    void onScanRadialLineEndIsSphere(TransactionContext&, const Method&);
    void onScanRadialLineEndIsPlane(TransactionContext&, const Method&);
    void onScanRadialLineEndIsCyl(TransactionContext&, const Method&);
    void onScanSphericalSelfCenter(TransactionContext&, const Method&);
    void onOnScanReport          (TransactionContext&, const Method&);

    // ---- Chapter 12 Rotary Table ----
    void onAlignPart               (TransactionContext&, const Method&);
    void onEnableRotaryTableVarCsy (TransactionContext&, const Method&);

    // ---- Chapter 13 Form Tester ----
    void onCenterPart    (TransactionContext&, const Method&);
    void onTiltPart      (TransactionContext&, const Method&);
    void onTiltCenterPart(TransactionContext&, const Method&);
    void onLockAxis      (TransactionContext&, const Method&);
    void onLockPosition  (TransactionContext&, const Method&);

    // ---- property helpers ----
    // Resolve a dotted property name (e.g. "Tool.PtMeasPar.Speed") to its
    // current numeric value. Returns false when the name is unknown.
    bool getPropValue(const std::string& name, double& out) const;

    // Shared PtMeas logic. Must be called with stateMu_ already held.
    // Used by onPtMeas, onPtMeasSelfCenter, onPtMeasSelfCenterLocked.
    void ptMeasImpl(TransactionContext&, const Method&);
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
    std::array<double, 3>       ijk_{0.0, 0.0, 1.0};            // orientation
    double                      rotaryR_{0.0};                  // degree
    bool                        homed_       = false;
    bool                        userEnabled_ = false;
    std::string                 activeCsy_   = "MachineCsy";
    std::map<std::string,
             std::array<double, 6>> csys_;     // 6 = (tx,ty,tz, rx,ry,rz)
    std::map<std::string, std::array<double, 6>> namedPartCsys_;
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
    bool                     rotaryTableVarCsyEnabled_ = false;
    // Ch.13 Form Tester state
    bool                     axisLocked_      = false;
    bool                     positionLocked_  = false;
};

} // namespace iplusplusdme
