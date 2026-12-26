"""Unified Python physical & control models for Arm-R9F actuators.

Covers both actuators used in the Arm-R9F 6-DOF robotic arm:
  - J2, J3: Unitree GO-M8010-6 (RS-485 4 Mbit/s, 6.33:1) — bench-identified at 1 kHz
  - J1, J4, J5, J6: Xiaomi CyberGear (CAN 1 Mbit/s, 7.75:1) — datasheet + digitized T-N curve
    + first-principles dynamic estimates (clearly tagged for later CAN bench confirmation)

All public simulation APIs use SI output-shaft units (rad, rad/s, N*m, kg*m^2) while
preserving internal rotor-side parameters and exact wire/protocol quantization & scaling.
"""
from __future__ import annotations

from dataclasses import asdict, dataclass, field
import json
import math
from pathlib import Path
from typing import Callable, Dict, List, Literal, Optional, Tuple
import numpy as np

TWO_PI = 2.0 * math.pi
Provenance = Literal["bench_validated", "datasheet", "digitized_official_curve", "estimated"]


@dataclass(frozen=True)
class TaggedValue:
    """A physical parameter paired with units, provenance, and uncertainty range."""
    value: float
    unit: str
    provenance: Provenance
    bounds: Optional[Tuple[float, float]] = None
    note: str = ""


@dataclass(frozen=True)
class BambuMaterialSpec:
    """Printed structural material & Bambu Studio default process assumptions."""
    name: str
    filament_density_kg_m3: float        # ISO 1183 TDS density (1200 kg/m^3 for Bambu PC)
    preset_density_kg_m3: float          # Bambu Studio filament JSON default (1040 kg/m^3)
    infill_ratio: float                  # 0.15 (15% Grid)
    nozzle_mm: float                     # 0.40 mm
    layer_height_mm: float               # 0.20 mm
    line_width_mm: float                 # 0.42 mm
    wall_loops: int                      # 2 loops (~0.84 mm wall)
    top_shell_layers: int                # 5 layers (1.0 mm)
    bottom_shell_layers: int             # 3 layers (0.6 mm)
    flow_ratio: float                    # 0.94
    tensile_strength_xy_mpa: float       # Bambu PC TDS ~58 MPa XY, ~25 MPa Z
    tensile_strength_z_mpa: float
    flexural_modulus_mpa: float          # ~2300 MPa solid PC
    hdt_045mpa_c: float                  # ~117 C heat deflection temperature

    def effective_density_thin_wall(self, volume_mm3: float, surface_area_mm2: float,
                                    use_tds_density: bool = True) -> float:
        """Estimate effective printed density when offline G-code slicing is unavailable.

        Models outer solid shell (~0.82 mm average thickness) + 15% sparse core, capped at 100%.
        When Bambu Studio CLI is available, prefer exact G-code extrusion path integration.
        """
        if volume_mm3 <= 0.0:
            return 0.0
        rho = self.filament_density_kg_m3 if use_tds_density else self.preset_density_kg_m3
        avg_shell_mm = 0.5 * (self.wall_loops * self.line_width_mm +
                              0.5 * (self.top_shell_layers + self.bottom_shell_layers) * self.layer_height_mm)
        shell_frac = min(1.0, (surface_area_mm2 * avg_shell_mm) / volume_mm3)
        solid_frac = shell_frac + (1.0 - shell_frac) * self.infill_ratio
        return rho * solid_frac * self.flow_ratio


BAMBU_PC_15_INFILL = BambuMaterialSpec(
    name="Bambu Lab PC (0.20mm Standard, 15% Grid, 2 walls)",
    filament_density_kg_m3=1200.0,
    preset_density_kg_m3=1040.0,
    infill_ratio=0.15,
    nozzle_mm=0.40,
    layer_height_mm=0.20,
    line_width_mm=0.42,
    wall_loops=2,
    top_shell_layers=5,
    bottom_shell_layers=3,
    flow_ratio=0.94,
    tensile_strength_xy_mpa=58.0,
    tensile_strength_z_mpa=25.0,
    flexural_modulus_mpa=2300.0,
    hdt_045mpa_c=117.0,
)


@dataclass(frozen=True)
class ActuatorSpec:
    """Complete physical, electrical, friction, sensor, and control specification of a joint actuator.

    Convention:
      - Parameters suffixed `_rotor` are on the motor shaft (pre-gearbox).
      - Parameters suffixed `_out` are on the joint output flange (post-gearbox).
      - Relation: q_rotor = N * q_out, tau_out = N * tau_rotor, J_out = N^2 * J_rotor.
    """
    model_id: str
    manufacturer: str
    model_name: str
    bus_type: str
    bus_baud_bps: int
    mit_gain_frame: Literal["rotor", "output"]  # Unitree uses rotor-side Kp/Kd; CyberGear uses output-side

    # Mechanical & mass properties (for 6-DOF link assembly)
    gear_ratio: float
    mass_total_kg: float
    mass_stator_kg: float
    mass_rotor_flange_kg: float
    outer_diameter_m: float
    axial_length_m: float
    housing_inertia_diag_kgm2: Tuple[float, float, float]  # (Ix, Iy, Iz_axial) about housing CoM

    # Electrical & operating envelope (24 V nominal)
    v_bus_nominal: float
    v_bus_min: float
    v_bus_max: float
    torque_continuous_out_nm: TaggedValue
    torque_peak_out_nm: TaggedValue
    speed_rated_out_rads: TaggedValue
    speed_no_load_out_rads: TaggedValue
    kt_out_nm_per_a: TaggedValue
    current_continuous_a: TaggedValue
    current_peak_a: TaggedValue
    phase_resistance_ohm: TaggedValue
    phase_inductance_h: TaggedValue
    max_temp_c: float

    # Digitized or modeled T-N curve points: tuple of (speed_out_rads, continuous_torque_out_nm)
    tn_continuous_curve: Tuple[Tuple[float, float], ...]

    # Identified / estimated dynamic parameters (expressed on rotor side for clean gear scaling)
    j_rotor_kgm2: TaggedValue
    b_rotor_nms_per_rad: TaggedValue
    tau_c_rotor_nm: TaggedValue
    tau_s_rotor_nm: TaggedValue
    w_stribeck_rotor_rads: TaggedValue
    tau_i_s: TaggedValue               # Inner FOC current/torque loop 1st-order time constant
    internal_foc_hz: float
    host_control_hz: float
    bus_rtt_us: TaggedValue
    transport_delay_s: TaggedValue

    # Sensor quantization & noise (output-side equivalents)
    encoder_bits: int
    pos_lsb_out_rad: float
    vel_lsb_out_rads: float
    tau_lsb_out_nm: float
    pos_noise_std_out_rad: TaggedValue
    vel_noise_std_out_rads: TaggedValue

    # Native MIT PD & firmware gain limits (expressed in `mit_gain_frame`)
    kp_range_native: Tuple[float, float]
    kd_range_native: Tuple[float, float]
    kp_scale_verified: TaggedValue
    kd_scale_verified: TaggedValue

    # Default / coarse-tuned controller presets
    default_vel_pi_out: Dict[str, float] = field(default_factory=dict)
    default_pos_cascade_out: Dict[str, float] = field(default_factory=dict)
    default_mit_pd_out: Dict[str, float] = field(default_factory=dict)
    notes: Tuple[str, ...] = ()

    # --- Derived output-side convenience properties ---
    @property
    def j_reflected_out_kgm2(self) -> float:
        return (self.gear_ratio ** 2) * self.j_rotor_kgm2.value

    @property
    def b_out_nms_per_rad(self) -> float:
        return (self.gear_ratio ** 2) * self.b_rotor_nms_per_rad.value

    @property
    def tau_c_out_nm(self) -> float:
        return self.gear_ratio * self.tau_c_rotor_nm.value

    @property
    def tau_s_out_nm(self) -> float:
        return self.gear_ratio * self.tau_s_rotor_nm.value

    @property
    def w_stribeck_out_rads(self) -> float:
        return self.w_stribeck_rotor_rads.value / self.gear_ratio

    @property
    def torque_peak_rotor_nm(self) -> float:
        return self.torque_peak_out_nm.value / self.gear_ratio

    @property
    def torque_continuous_rotor_nm(self) -> float:
        return self.torque_continuous_out_nm.value / self.gear_ratio

    @property
    def mechanical_tau_s(self) -> float:
        return self.j_rotor_kgm2.value / max(self.b_rotor_nms_per_rad.value, 1e-12)

    @property
    def torque_bw_hz(self) -> float:
        return 1.0 / (TWO_PI * self.tau_i_s.value)

    def max_torque_at_speed(self, omega_out_rads: float, v_bus: Optional[float] = None,
                            continuous: bool = False) -> Tuple[float, float]:
        """Return allowable output torque bounds (tau_min, tau_max) [N*m] at speed omega_out_rads.

        Models both current/torque ceiling and voltage/back-EMF speed droop at `v_bus`.
        Braking (opposing motion) retains full current-limited torque up to peak rating.
        """
        vb = self.v_bus_nominal if v_bus is None else v_bus
        v_scale = max(0.1, vb / self.v_bus_nominal)
        w_nl = self.speed_no_load_out_rads.value * v_scale
        tau_cap = self.torque_continuous_out_nm.value if continuous else self.torque_peak_out_nm.value

        if continuous and len(self.tn_continuous_curve) >= 2:
            # Interpolate official/modeled continuous T-N curve in motoring quadrant
            ws = np.array([p[0] * v_scale for p in self.tn_continuous_curve])
            ts = np.array([p[1] for p in self.tn_continuous_curve])
            w_abs = abs(omega_out_rads)
            if w_abs <= ws[0]:
                tau_motor = min(tau_cap, float(ts[0]))
            elif w_abs >= w_nl:
                tau_motor = 0.0
            else:
                tau_motor = float(np.interp(w_abs, ws, ts, right=0.0))
        else:
            # Voltage-limited linear droop above corner speed: tau_v = tau_stall_v * (1 - w / w_nl)
            # Corner speed occurs where back-EMF + I*R hits V_bus.
            w_abs = abs(omega_out_rads)
            r_eff = max(self.phase_resistance_ohm.value, 0.05)
            ke_eff = vb / max(w_nl, 1e-3)  # Effective output back-EMF constant [V*s/rad]
            i_avail = max(0.0, (vb - ke_eff * w_abs) / (1.5 * r_eff))
            tau_v = self.kt_out_nm_per_a.value * i_avail
            tau_motor = min(tau_cap, tau_v)

        if omega_out_rads >= 0.0:
            return (-tau_cap, tau_motor)
        return (-tau_motor, tau_cap)

    def mit_gains_to_output(self, kp_native: float, kd_native: float) -> Tuple[float, float]:
        """Convert native wire Kp/Kd to output-shaft stiffness [N*m/rad] & damping [N*m*s/rad]."""
        if self.mit_gain_frame == "rotor":
            n2 = self.gear_ratio ** 2
            return kp_native * n2, kd_native * n2
        return kp_native, kd_native

    def output_gains_to_mit(self, kp_out: float, kd_out: float) -> Tuple[float, float]:
        """Convert output-shaft stiffness & damping to native wire Kp/Kd."""
        if self.mit_gain_frame == "rotor":
            n2 = self.gear_ratio ** 2
            return kp_out / n2, kd_out / n2
        return kp_out, kd_out

    def friction_torque_out(self, omega_out_rads: float) -> float:
        """Smooth Stribeck + Coulomb + viscous friction torque at output shaft [N*m]."""
        w_st = max(self.w_stribeck_out_rads, 1e-3)
        tc = self.tau_c_out_nm
        ts = self.tau_s_out_nm
        mag = tc + (ts - tc) * math.exp(-((omega_out_rads / (3.0 * w_st)) ** 2))
        return mag * math.tanh(omega_out_rads / w_st) + self.b_out_nms_per_rad * omega_out_rads

    def linearized_state_space(self, j_ext_out_kgm2: float = 0.0,
                               include_torque_lag: bool = True) -> Tuple[np.ndarray, np.ndarray, np.ndarray, np.ndarray]:
        """Return continuous-time linearized output-shaft state-space (A, B, C, D).

        Input u = tau_cmd_out [N*m].
        If include_torque_lag=True:  x = [q_out, w_out, tau_em_out]^T
        If include_torque_lag=False: x = [q_out, w_out]^T
        Output y = [q_out, w_out]^T.
        """
        j_tot = self.j_reflected_out_kgm2 + j_ext_out_kgm2
        b_tot = self.b_out_nms_per_rad
        if include_torque_lag:
            ti = self.tau_i_s.value
            A = np.array([
                [0.0, 1.0, 0.0],
                [0.0, -b_tot / j_tot, 1.0 / j_tot],
                [0.0, 0.0, -1.0 / ti],
            ], dtype=float)
            B = np.array([[0.0], [0.0], [1.0 / ti]], dtype=float)
            C = np.array([[1.0, 0.0, 0.0], [0.0, 1.0, 0.0]], dtype=float)
            D = np.zeros((2, 1), dtype=float)
        else:
            A = np.array([
                [0.0, 1.0],
                [0.0, -b_tot / j_tot],
            ], dtype=float)
            B = np.array([[0.0], [1.0 / j_tot]], dtype=float)
            C = np.eye(2, dtype=float)
            D = np.zeros((2, 1), dtype=float)
        return A, B, C, D

    def to_dict(self) -> Dict:
        d = asdict(self)
        d["derived_output_side"] = {
            "j_reflected_out_kgm2": self.j_reflected_out_kgm2,
            "b_out_nms_per_rad": self.b_out_nms_per_rad,
            "tau_c_out_nm": self.tau_c_out_nm,
            "tau_s_out_nm": self.tau_s_out_nm,
            "mechanical_tau_s": self.mechanical_tau_s,
            "torque_bw_hz": self.torque_bw_hz,
        }
        return d


# ==============================================================================
# 1. UNITREE GO-M8010-6 (Arm-R9F J2, J3) — BENCH-IDENTIFIED AT 1 kHz ON ARM-R9F
# ==============================================================================
# Housing cylinder approx: OD 94.5 mm avg (96.5 x 92.5), L = 42.3 mm, mass = 0.530 kg
_U_M = 0.530
_U_R = 0.0472
_U_L = 0.0423
_U_IZ = 0.5 * _U_M * _U_R ** 2
_U_IXY = _U_M * (3.0 * _U_R ** 2 + _U_L ** 2) / 12.0

UNITREE_GO_M8010_6 = ActuatorSpec(
    model_id="unitree-go-m8010-6-r9f-v1",
    manufacturer="Unitree Robotics",
    model_name="GO-M8010-6",
    bus_type="RS-485 half-duplex",
    bus_baud_bps=4_000_000,
    mit_gain_frame="rotor",
    gear_ratio=6.33,
    mass_total_kg=0.530,
    mass_stator_kg=0.465,
    mass_rotor_flange_kg=0.065,
    outer_diameter_m=0.0945,
    axial_length_m=0.0423,
    housing_inertia_diag_kgm2=(_U_IXY, _U_IXY, _U_IZ),
    v_bus_nominal=24.0,
    v_bus_min=12.0,
    v_bus_max=30.0,
    torque_continuous_out_nm=TaggedValue(
        12.0, "N*m", "estimated", (10.0, 14.0),
        "Unitree datasheet specifies peak 23.7 N*m; ~12 N*m (~50% peak) conservative continuous thermal ceiling pending thermal soak",
    ),
    torque_peak_out_nm=TaggedValue(23.7, "N*m", "datasheet", None, "Official peak output torque at 24 V"),
    speed_rated_out_rads=TaggedValue(22.0, "rad/s", "estimated", (20.0, 25.0), "Estimated loaded continuous knee speed at 24 V"),
    speed_no_load_out_rads=TaggedValue(30.0, "rad/s", "datasheet", None, "Official max output speed 30 rad/s (~286.5 rpm) at 24 V"),
    kt_out_nm_per_a=TaggedValue(0.63895, "N*m/A", "datasheet", None, "Official output torque constant (0.10094 N*m/A rotor)"),
    current_continuous_a=TaggedValue(18.8, "A", "estimated", (15.0, 22.0), "Corresponding to ~12 N*m continuous"),
    current_peak_a=TaggedValue(40.0, "A", "datasheet", None, "Official max relative current"),
    phase_resistance_ohm=TaggedValue(
        0.18, "Ohm", "estimated", (0.12, 0.28),
        "Not published by Unitree; inferred from 24 V / 40 A peak envelope and class-matched QDD PMSM",
    ),
    phase_inductance_h=TaggedValue(120e-6, "H", "estimated", (80e-6, 200e-6), "Not published by Unitree"),
    max_temp_c=85.0,
    tn_continuous_curve=(
        (0.0, 12.0),
        (20.0, 12.0),
        (24.0, 9.0),
        (27.0, 5.0),
        (30.0, 0.0),
    ),
    # Bench-identified on Arm-R9F (21 trials, 1 kHz, 24 V, 20-23 C; cross-val R^2 = 0.9977-0.9999)
    j_rotor_kgm2=TaggedValue(
        1.5832e-4, "kg*m^2", "bench_validated", (1.50e-4, 1.66e-4),
        "Global ODE fit across ramp, coast-down, square waves & 15 rad/s PI; J_out = 6.344e-3 kg*m^2",
    ),
    b_rotor_nms_per_rad=TaggedValue(
        6.6070e-4, "N*m*s/rad", "bench_validated", (5.5e-4, 7.5e-4),
        "B_out = 26.473e-3 N*m*s/rad",
    ),
    tau_c_rotor_nm=TaggedValue(0.0322, "N*m", "bench_validated", (0.028, 0.038), "tau_c_out = 0.204 N*m"),
    tau_s_rotor_nm=TaggedValue(0.0585, "N*m", "bench_validated", (0.053, 0.064), "tau_s_out = 0.370 N*m"),
    w_stribeck_rotor_rads=TaggedValue(0.50, "rad/s", "bench_validated", (0.3, 1.0), "Stribeck transition width"),
    tau_i_s=TaggedValue(0.00031, "s", "bench_validated", (0.0002, 0.0006), "Inner FOC torque lag (bw ~512 Hz)"),
    internal_foc_hz=6000.0,
    host_control_hz=1000.0,
    bus_rtt_us=TaggedValue(99.0, "us", "bench_validated", (97.0, 102.0), "Measured USART3 4 Mbit/s DMA RTT"),
    transport_delay_s=TaggedValue(0.001, "s", "bench_validated", (0.0009, 0.0012), "1-sample host 1 kHz ZOH + bus delay"),
    encoder_bits=15,
    pos_lsb_out_rad=TWO_PI / (32768.0 * 6.33),
    vel_lsb_out_rads=TWO_PI / (256.0 * 6.33),
    tau_lsb_out_nm=6.33 / 256.0,
    pos_noise_std_out_rad=TaggedValue(math.radians(0.00107), "rad", "bench_validated", None, "Static std 0.00107 deg"),
    vel_noise_std_out_rads=TaggedValue(0.0346, "rad/s", "bench_validated", None, "Static std 0.219 rad/s rotor"),
    kp_range_native=(0.0, 25.599),
    kd_range_native=(0.0, 25.599),
    kp_scale_verified=TaggedValue(1.029, "-", "bench_validated", (0.98, 1.06), "Verified on 30/15 deg native MIT PD steps (R^2=0.9993)"),
    kd_scale_verified=TaggedValue(1.060, "-", "bench_validated", (0.98, 1.08), "Verified on native Kd & MIT PD steps (R^2=0.9977)"),
    default_vel_pi_out={"kp_out": 0.018 * 6.33 ** 2, "ki_out": 0.25 * 6.33 ** 2, "kp_rotor": 0.018, "ki_rotor": 0.25, "tau_lim_out": 1.2 * 6.33},
    default_pos_cascade_out={"pos_kp": 28.0, "vmax_out": 15.0, "vel_kp_out": 0.018 * 6.33 ** 2, "vel_ki_out": 0.25 * 6.33 ** 2, "tau_lim_out": 1.2 * 6.33},
    default_mit_pd_out={"kp_out": 1.0 * 6.33 ** 2, "kd_out": 0.035 * 6.33 ** 2, "kp_rotor": 1.0, "kd_rotor": 0.035},
    notes=(
        "Bench-identified on Arm-R9F (ID=0, 24 V, 20-23 C, 0 CRC errors across 32,200+ endurance frames).",
        "Telemetry fbk_tau attenuates ~0.61-0.73x on fast 4-25 ms reversals while converging to ~0.96x in steady state; mechanical plant uses unity cmd_tau.",
        "Never hot-plug XT30 under 24 V power.",
    ),
)


# ==============================================================================
# 2. XIAOMI CYBERGEAR (Arm-R9F J1, J4, J5, J6) — DATASHEET + OFFICIAL T-N CURVE
# ==============================================================================
# Housing cylinder approx: OD 78 mm effective (75 mm body + mounting ears 80.5 mm), L = 36.5 mm, m = 0.317 kg
_C_M = 0.317
_C_R = 0.039
_C_L = 0.0365
_C_IZ = 0.5 * _C_M * _C_R ** 2
_C_IXY = _C_M * (3.0 * _C_R ** 2 + _C_L ** 2) / 12.0

# Digitized official T-N points from SRA_CyberGear_Analysis/official/TN.csv (average of two calibrations)
# rpm -> rad/s = rpm * 2*pi / 60
def _rpm(r: float) -> float:
    return r * TWO_PI / 60.0


XIAOMI_CYBERGEAR = ActuatorSpec(
    model_id="xiaomi-cybergear-r9f-v1",
    manufacturer="Xiaomi Robotics",
    model_name="CyberGear",
    bus_type="Classic CAN 2.0B Extended",
    bus_baud_bps=1_000_000,
    mit_gain_frame="output",
    gear_ratio=7.75,
    mass_total_kg=0.317,
    mass_stator_kg=0.282,
    mass_rotor_flange_kg=0.035,
    outer_diameter_m=0.0805,
    axial_length_m=0.0365,
    housing_inertia_diag_kgm2=(_C_IXY, _C_IXY, _C_IZ),
    v_bus_nominal=24.0,
    v_bus_min=16.0,
    v_bus_max=28.0,
    torque_continuous_out_nm=TaggedValue(4.0, "N*m", "datasheet", None, "Official continuous rated output torque at 24 V"),
    torque_peak_out_nm=TaggedValue(12.0, "N*m", "datasheet", None, "Official peak output torque"),
    speed_rated_out_rads=TaggedValue(_rpm(240.0), "rad/s", "datasheet", (_rpm(216.0), _rpm(264.0)), "Official rated speed 240 rpm +/-10%"),
    speed_no_load_out_rads=TaggedValue(_rpm(296.0), "rad/s", "datasheet", (_rpm(266.4), _rpm(325.6)), "Official no-load speed 296 rpm +/-10%"),
    kt_out_nm_per_a=TaggedValue(0.87, "N*m/A", "datasheet", None, "Official output torque constant (0.1123 N*m/A rotor)"),
    current_continuous_a=TaggedValue(6.5, "A", "datasheet", (5.85, 7.15), "Official continuous max phase current 6.5 A +/-10%"),
    current_peak_a=TaggedValue(23.0, "A", "datasheet", (20.7, 25.3), "Official peak phase current 23 A +/-10%"),
    phase_resistance_ohm=TaggedValue(0.225, "Ohm", "datasheet", (0.20, 0.25), "Line-to-line 0.45 Ohm +/-10% -> R_phase = 0.225 Ohm"),
    phase_inductance_h=TaggedValue(263e-6, "H", "datasheet", (187e-6, 339e-6), "Official motor inductance 187-339 uH"),
    max_temp_c=80.0,
    tn_continuous_curve=(
        (0.0, 4.0),
        (_rpm(240.0), 4.0),
        (_rpm(243.5), 4.0),
        (_rpm(249.3), 3.5),
        (_rpm(255.0), 3.0),
        (_rpm(260.8), 2.5),
        (_rpm(266.0), 2.0),
        (_rpm(271.0), 1.5),
        (_rpm(276.0), 1.0),
        (_rpm(278.6), 0.75),
        (_rpm(296.0), 0.0),
    ),
    # Dynamic estimates (clearly tagged 'estimated' until U4 CAN transceiver is replaced and CyberGear bench-identified!)
    j_rotor_kgm2=TaggedValue(
        4.50e-5, "kg*m^2", "estimated", (3.0e-5, 7.0e-5),
        "Not published in datasheet; estimated from ~Ø58 mm outer-rotor BLDC bell + 7.75:1 sun/planets -> J_out = 2.70e-3 kg*m^2 (re-identify on CAN bench after U4 rework)",
    ),
    b_rotor_nms_per_rad=TaggedValue(
        2.50e-4, "N*m*s/rad", "estimated", (1.3e-4, 5.0e-4),
        "Estimated from 0.5 Arms no-load current & 7.75:1 planetary loss -> B_out = 15.0e-3 N*m*s/rad",
    ),
    tau_c_rotor_nm=TaggedValue(
        0.018, "N*m", "estimated", (0.010, 0.032),
        "Estimated kinetic Coulomb friction -> tau_c_out = 0.140 N*m",
    ),
    tau_s_rotor_nm=TaggedValue(
        0.028, "N*m", "estimated", (0.016, 0.045),
        "Estimated static breakaway friction -> tau_s_out = 0.217 N*m",
    ),
    w_stribeck_rotor_rads=TaggedValue(0.50, "rad/s", "estimated", (0.3, 1.0), "Stribeck transition width"),
    tau_i_s=TaggedValue(
        0.00060, "s", "estimated", (0.0003, 0.0012),
        "Estimated FOC current loop with default cur_kp=0.125, cur_ki=0.0158, cur_filt_gain=0.1 (~265 Hz)",
    ),
    internal_foc_hz=20000.0,
    host_control_hz=1000.0,
    bus_rtt_us=TaggedValue(320.0, "us", "estimated", (220.0, 500.0), "Classic CAN 1 Mbps 29-bit ext 8B request+reply (~260 us wire + MCU)"),
    transport_delay_s=TaggedValue(0.001, "s", "estimated", (0.0005, 0.002), "1-sample host 1 kHz ZOH + CAN scheduling delay"),
    encoder_bits=14,
    pos_lsb_out_rad=25.0 / 65535.0,     # Wire range [-12.5, +12.5] rad over uint16
    vel_lsb_out_rads=60.0 / 65535.0,    # Wire range [-30, +30] rad/s over uint16
    tau_lsb_out_nm=24.0 / 65535.0,      # Wire range [-12, +12] N*m over uint16
    pos_noise_std_out_rad=TaggedValue(TWO_PI / 16384.0 * 0.5, "rad", "estimated", None, "~0.5 LSB of 14-bit encoder (0.011 deg)"),
    vel_noise_std_out_rads=TaggedValue(0.040, "rad/s", "estimated", (0.02, 0.08), "Estimated internal speed observer noise"),
    kp_range_native=(0.0, 500.0),       # Output-side N*m/rad directly!
    kd_range_native=(0.0, 5.0),         # Output-side N*m*s/rad directly!
    kp_scale_verified=TaggedValue(1.0, "-", "datasheet", (0.95, 1.05), "MIT law tau_out = Kp*(q*-q) + Kd*(w*-w) + tau_ff"),
    kd_scale_verified=TaggedValue(1.0, "-", "datasheet", (0.95, 1.05), "Direct output-side N*m*s/rad"),
    default_vel_pi_out={"kp_out": 0.45, "ki_out": 6.0, "tau_lim_out": 4.0, "firmware_default_spd_kp": 1.0, "firmware_default_spd_ki": 0.002},
    default_pos_cascade_out={"pos_kp": 24.0, "vmax_out": 15.0, "vel_kp_out": 0.45, "vel_ki_out": 6.0, "tau_lim_out": 4.0, "firmware_default_loc_kp": 30.0},
    default_mit_pd_out={"kp_out": 25.0, "kd_out": 1.0},
    notes=(
        "Electrical, mass, dimensions & T-N curve come from Xiaomi official datasheet + SRA_CyberGear_Analysis/official/TN.csv.",
        "Dynamic parameters (J_rotor, B, tau_c, tau_s, tau_i) are physics-based estimates pending Arm-R9F CAN bench identification after U4 transceiver replacement.",
        "CAUTION: CyberGear MIT Kp/Kd are in OUTPUT-shaft units (N*m/rad, N*m*s/rad), whereas Unitree GO-M8010-6 Kp/Kd are in ROTOR-shaft units (divide output gain by 6.33^2 = 40.07).",
    ),
)

# Arm-R9F 6-axis joint actuator assignment
ARM_R9F_JOINT_MAP: Tuple[Tuple[str, str, ActuatorSpec], ...] = (
    ("J1", "Base Yaw (CAN ID 1)", XIAOMI_CYBERGEAR),
    ("J2", "Shoulder Pitch (RS-485 ID 2)", UNITREE_GO_M8010_6),
    ("J3", "Elbow Pitch (RS-485 ID 3)", UNITREE_GO_M8010_6),
    ("J4", "Forearm Roll (CAN ID 4)", XIAOMI_CYBERGEAR),
    ("J5", "Wrist Pitch (CAN ID 5)", XIAOMI_CYBERGEAR),
    ("J6", "Tool Roll (CAN ID 6)", XIAOMI_CYBERGEAR),
)


def get_arm_r9f_actuators() -> List[ActuatorSpec]:
    """Return ordered list [J1..J6] of ActuatorSpec for Arm-R9F."""
    return [spec for _, _, spec in ARM_R9F_JOINT_MAP]


@dataclass
class MotorState:
    """Instantaneous output-shaft state of a single joint actuator."""
    q_out_rad: float = 0.0
    w_out_rads: float = 0.0
    tau_em_out_nm: float = 0.0
    temp_c: float = 25.0


@dataclass
class SimResult:
    """Time-domain simulation result (all output-shaft SI units)."""
    t_s: np.ndarray
    q_out_rad: np.ndarray
    w_out_rads: np.ndarray
    tau_cmd_out_nm: np.ndarray
    tau_em_out_nm: np.ndarray
    tau_load_out_nm: np.ndarray
    ref: np.ndarray
    saturated: np.ndarray
    i_phase_a: np.ndarray
    power_elec_w: np.ndarray

    @property
    def q_out_deg(self) -> np.ndarray:
        return np.degrees(self.q_out_rad)


class JointActuatorModel:
    """High-fidelity nonlinear joint actuator simulator (10 kHz plant + 1 kHz host controller).

    Supports:
      - 'torque'      : pure FOC torque command (open-loop)
      - 'mit_pd'      : internal motor MIT impedance law (at internal FOC rate)
      - 'vel_pi'      : host 1 kHz outer PI velocity loop with anti-windup
      - 'pos_cascade' : host 1 kHz P-position -> speed cap -> PI-velocity cascade (+ optional tau_ff)
    """

    def __init__(self, spec: ActuatorSpec, j_ext_out_kgm2: float = 0.0,
                 v_bus: Optional[float] = None, enable_noise: bool = False,
                 enable_quantization: bool = True, seed: int = 42):
        self.spec = spec
        self.j_ext_out_kgm2 = j_ext_out_kgm2
        self.v_bus = spec.v_bus_nominal if v_bus is None else v_bus
        self.enable_noise = enable_noise
        self.enable_quantization = enable_quantization
        self.rng = np.random.default_rng(seed)

    def _quant(self, val: float, lsb: float) -> float:
        if not self.enable_quantization or lsb <= 0.0:
            return val
        return round(val / lsb) * lsb

    def _step_plant_sub(self, q: float, w: float, tau_em: float, tau_cmd_out: float,
                        tau_load_out: float, dt: float) -> Tuple[float, float, float, bool]:
        s = self.spec
        j_tot = s.j_reflected_out_kgm2 + self.j_ext_out_kgm2
        t_min, t_max = s.max_torque_at_speed(w, v_bus=self.v_bus, continuous=False)
        u_sat = max(t_min, min(t_max, tau_cmd_out))
        is_sat = abs(u_sat - tau_cmd_out) > 1e-9

        alpha_i = 1.0 - math.exp(-dt / max(s.tau_i_s.value, 1e-6))
        tau_em = tau_em + alpha_i * (u_sat - tau_em)

        ts_out = s.tau_s_out_nm
        w_stick = 0.05 / s.gear_ratio
        net_drive = tau_em - tau_load_out
        if abs(w) < w_stick and abs(net_drive) < ts_out:
            w = 0.0
        else:
            t_fric = s.friction_torque_out(w)
            acc = (net_drive - t_fric) / j_tot
            w_new = w + acc * dt
            if w * w_new < 0.0 and abs(net_drive) < ts_out:
                w = 0.0
            else:
                w = w_new
        q = q + w * dt
        return q, w, tau_em, is_sat

    def simulate(
        self,
        t_s: np.ndarray,
        mode: Literal["torque", "mit_pd", "vel_pi", "pos_cascade"],
        ref_fn: Callable[[float], float],
        *,
        load_fn: Optional[Callable[[float, float, float], float]] = None,
        ff_fn: Optional[Callable[[float, float, float], float]] = None,
        kp_out: float = 0.0,
        kd_out: float = 0.0,
        vel_kp_out: float = 0.0,
        vel_ki_out: float = 0.0,
        pos_kp: float = 0.0,
        vmax_out: float = 15.0,
        tau_lim_out: Optional[float] = None,
        init_state: Optional[MotorState] = None,
        substeps: int = 10,
    ) -> SimResult:
        """Simulate actuator over uniform or nearly-uniform host time grid `t_s`."""
        s = self.spec
        n = len(t_s)
        q = np.zeros(n)
        w = np.zeros(n)
        tau_em = np.zeros(n)
        tau_cmd = np.zeros(n)
        tau_load = np.zeros(n)
        ref = np.zeros(n)
        sat_arr = np.zeros(n, dtype=bool)
        if init_state is not None:
            q[0] = init_state.q_out_rad
            w[0] = init_state.w_out_rads
            tau_em[0] = init_state.tau_em_out_nm

        lim = s.torque_peak_out_nm.value if tau_lim_out is None else min(tau_lim_out, s.torque_peak_out_nm.value)
        vel_integ = 0.0
        u_prev = 0.0
        ref_prev = ref_fn(float(t_s[0]))
        ff_prev = 0.0

        # Scale effective native MIT gains if modeling real verified gain ratio
        kp_eff = kp_out
        kd_eff = kd_out
        n_sub = max(1, int(substeps))

        for k in range(n - 1):
            tk = float(t_s[k])
            dt_full = float(t_s[k + 1] - t_s[k])
            r_k = float(ref_fn(tk))
            ref[k] = r_k

            # Measured feedback at host step k (with optional sensor noise + quantization)
            q_meas = self._quant(q[k] + (self.rng.normal(0.0, s.pos_noise_std_out_rad.value) if self.enable_noise else 0.0), s.pos_lsb_out_rad)
            w_meas = self._quant(w[k] + (self.rng.normal(0.0, s.vel_noise_std_out_rads.value) if self.enable_noise else 0.0), s.vel_lsb_out_rads)
            ff_k = float(ff_fn(tk, q_meas, w_meas)) if ff_fn is not None else 0.0

            if mode == "torque":
                u_k = max(-lim, min(lim, r_k + ff_k))
                u_k = self._quant(u_k, s.tau_lsb_out_nm)
            elif mode == "vel_pi":
                err = r_k - w_meas
                u_raw = vel_kp_out * err + vel_integ + ff_k
                u_clamped = max(-lim, min(lim, u_raw))
                is_clamped = abs(u_clamped - u_raw) > 1e-12
                if (not is_clamped) or (u_clamped >= lim and err < 0.0) or (u_clamped <= -lim and err > 0.0):
                    vel_integ = max(-lim, min(lim, vel_integ + vel_ki_out * err * dt_full))
                u_k = self._quant(u_clamped, s.tau_lsb_out_nm)
            elif mode == "pos_cascade":
                perr = r_k - q_meas
                w_ref = max(-vmax_out, min(vmax_out, pos_kp * perr))
                verr = w_ref - w_meas
                u_raw = vel_kp_out * verr + vel_integ + ff_k
                u_clamped = max(-lim, min(lim, u_raw))
                is_clamped = abs(u_clamped - u_raw) > 1e-12
                if (not is_clamped) or (u_clamped >= lim and verr < 0.0) or (u_clamped <= -lim and verr > 0.0):
                    vel_integ = max(-lim, min(lim, vel_integ + vel_ki_out * verr * dt_full))
                u_k = self._quant(u_clamped, s.tau_lsb_out_nm)
            elif mode == "mit_pd":
                # Host sends delayed (q_des, w_des=0, tau_ff); inner loop runs inside plant substeps
                u_k = ff_k
            else:
                raise ValueError(f"Unsupported mode: {mode}")

            tau_cmd[k] = u_k
            # 1-sample host transport delay (cmd sent at step k acts during step k+1)
            u_act = u_prev
            ref_act = ref_prev
            ff_act = ff_prev
            u_prev = u_k
            ref_prev = r_k
            ff_prev = ff_k

            qk, wk, tek = q[k], w[k], tau_em[k]
            dt_sub = dt_full / n_sub
            any_sat = False
            tl_val = 0.0
            for j in range(n_sub):
                tj = tk + j * dt_sub
                tl_val = float(load_fn(tj, qk, wk)) if load_fn is not None else 0.0
                if mode == "mit_pd":
                    # Native MIT law executes internally at high rate (6 kHz / 20 kHz)
                    if kp_eff == 0.0 and kd_eff > 0.0:
                        # Pure velocity damping mode: ref_act is target output speed [rad/s]
                        u_in = ff_act + kd_eff * (ref_act - wk)
                    else:
                        u_in = ff_act + kp_eff * (ref_act - qk) + kd_eff * (0.0 - wk)
                    u_in = max(-lim, min(lim, u_in))
                else:
                    u_in = u_act
                qk, wk, tek, sat_j = self._step_plant_sub(qk, wk, tek, u_in, tl_val, dt_sub)
                any_sat = any_sat or sat_j

            q[k + 1], w[k + 1], tau_em[k + 1] = qk, wk, tek
            tau_load[k] = tl_val
            sat_arr[k] = any_sat

        ref[-1] = float(ref_fn(float(t_s[-1])))
        tau_cmd[-1] = tau_cmd[-2]
        tau_load[-1] = tau_load[-2]
        i_phase = tau_em / max(s.kt_out_nm_per_a.value, 1e-6)
        p_mech = tau_em * w
        p_cu = 1.5 * (i_phase ** 2) * s.phase_resistance_ohm.value
        p_elec = p_mech + p_cu
        return SimResult(
            t_s=t_s,
            q_out_rad=q,
            w_out_rads=w,
            tau_cmd_out_nm=tau_cmd,
            tau_em_out_nm=tau_em,
            tau_load_out_nm=tau_load,
            ref=ref,
            saturated=sat_arr,
            i_phase_a=i_phase,
            power_elec_w=p_elec,
        )


def export_catalog_json(path: str | Path) -> Path:
    """Export versioned JSON catalog of Arm-R9F actuators and Bambu PC material."""
    out = Path(path)
    out.parent.mkdir(parents=True, exist_ok=True)
    payload = {
        "schema_version": "ArmSimActuators.v1",
        "board": "Arm-R9F",
        "bambu_pc_material": asdict(BAMBU_PC_15_INFILL),
        "joint_assignment": [
            {"joint": j, "role": role, "model_id": spec.model_id, "bus": spec.bus_type}
            for j, role, spec in ARM_R9F_JOINT_MAP
        ],
        "actuators": {
            UNITREE_GO_M8010_6.model_id: UNITREE_GO_M8010_6.to_dict(),
            XIAOMI_CYBERGEAR.model_id: XIAOMI_CYBERGEAR.to_dict(),
        },
    }
    out.write_text(json.dumps(payload, indent=2, ensure_ascii=False), encoding="utf-8")
    return out
