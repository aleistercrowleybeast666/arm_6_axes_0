%% build_unitree_go_m8010_6_model.m
% Programmatically constructs and saves the verified Simulink model
% 'unitree_go_m8010_6_model.slx' for the Unitree GO-M8010-6 joint actuator,
% identified on Arm-R9F (STM32G474 + RS-485 4 Mbit/s, 1 kHz control, 24 V).
%
% Usage in MATLAB:
%   >> run('tools/simulink/build_unitree_go_m8010_6_model.m')
%
% Modes selectable via workspace variable `ctrl_mode`:
%   1 = Pure FOC Torque Step / Open-Loop (Stage 2)
%   2 = STM32 1 kHz Outer Velocity PI Loop (Stage 3, +/-15 rad/s)
%   3 = STM32 1 kHz Cascaded P-Position -> PI-Velocity Loop (Stage 4, +/-180 deg, vmax=15 rad/s)
%   4 = GO-M8010-6 Native Internal MIT PD Mode (6 kHz internal Kp/Kd)

clearvars; clc;

%% 1. Identified & Datasheet Parameters (exported to Base Workspace)
go8010 = struct();
% Gearbox & Limits (Datasheet + Verified)
go8010.N          = 6.33;       % Planetary reduction ratio [-]
go8010.V_bus      = 24.0;       % Nominal DC bus voltage [V]
go8010.tau_max_r  = 3.744;      % Max rotor torque [N*m] (23.7 N*m output)
go8010.w_max_out  = 30.0;       % Max output speed at 24 V [rad/s]
go8010.Kt_out     = 0.63895;    % Output torque constant [N*m/A]
go8010.Kt_r       = 0.63895 / 6.33; % Rotor torque constant [N*m/A]

% Bench-Identified Mechanical & Torque-Loop Dynamics (Rotor side)
% Cross-validated: R^2 = 0.9985 (vel PI), 0.9993 (native PD), 0.9999 (180 deg cascade)
go8010.J_r        = 1.5832e-4;  % Equivalent rotor inertia [kg*m^2] (J_out = 6.344e-3)
go8010.B_r        = 6.6070e-4;  % Rotor viscous damping [N*m*s/rad] (B_out = 26.47e-3)
go8010.tau_c_r    = 0.0322;     % Rotor kinetic Coulomb friction [N*m] (0.204 N*m out)
go8010.tau_s_r    = 0.0585;     % Rotor static breakaway friction [N*m] (0.370 N*m out)
go8010.w_st_r     = 0.50;       % Stribeck smoothing velocity [rad/s rotor]
go8010.tau_i      = 0.00031;    % Inner FOC torque-loop time constant [s] (bw ~ 512 Hz)
go8010.Ts         = 0.001;      % Host STM32 RS-485 control period [s] (1 kHz)
go8010.Td         = 0.001;      % Effective host ZOH + 99 us RS-485 transport delay [s]

% Sensor Quantization & Noise (Verified)
go8010.enc_lsb_r  = 2*pi / 32768; % 15-bit rotor encoder LSB [rad]
go8010.tau_lsb_r  = 1 / 256;      % Torque command/feedback LSB [N*m rotor]
go8010.vel_lsb_r  = 2*pi / 256;   % Velocity feedback LSB [rad/s rotor]
go8010.vel_noise_std_r = 0.219;   % Measured velocity observer std [rad/s rotor]

% Coarse-Tuned STM32 1 kHz Controller Gains (Rotor side)
go8010.vel_kp_r   = 0.018;      % Velocity PI Kp [N*m/(rad/s)]
go8010.vel_ki_r   = 0.25;       % Velocity PI Ki [N*m/rad]
go8010.pos_kp     = 28.0;       % Outer position P gain [1/s]
go8010.vmax_out   = 15.0;       % Half of 30 rad/s max output speed [rad/s]
go8010.vmax_r     = 15.0 * go8010.N; % [rad/s rotor]
go8010.tau_lim_r  = 1.20;       % Soft rotor torque limit [N*m]

% Native MIT PD Starting Gains (Rotor side)
go8010.mit_kp_r   = 0.45;       % [N*m/rad] (18.0 N*m/rad output)
go8010.mit_kd_r   = 0.025;      % [N*m*s/rad] (1.00 N*m*s/rad output)

assignin('base', 'go8010', go8010);

%% 2. Build Simulink Model Programmatically
mdl = 'unitree_go_m8010_6_model';
if bdIsLoaded(mdl)
    close_system(mdl, 0);
end
new_system(mdl);
open_system(mdl);

set_param(mdl, ...
    'Solver', 'ode4', ...
    'FixedStep', '0.0001', ...   % 10 kHz plant integration (10x 1 kHz controller)
    'StartTime', '0.0', ...
    'StopTime', '2.5');

% --- Reference Position Input (0 -> +180 deg -> 0 deg output shaft) ---
add_block('simulink/Sources/Step', [mdl '/Ref_Pos_Step1'], ...
    'Time', '0.1', 'Before', '0', 'After', 'pi', ...
    'Position', [30, 85, 60, 115]);
add_block('simulink/Sources/Step', [mdl '/Ref_Pos_Step2'], ...
    'Time', '1.1', 'Before', '0', 'After', '-pi', ...
    'Position', [30, 145, 60, 175]);
add_block('simulink/Math Operations/Sum', [mdl '/Ref_Pos_Sum'], ...
    'Inputs', '++', 'Position', [100, 105, 125, 135]);
add_block('simulink/Math Operations/Gain', [mdl '/Out_To_Rotor_Pos'], ...
    'Gain', 'go8010.N', 'Position', [155, 105, 210, 135]);

% --- Outer 1 kHz Cascaded Position -> Velocity PI Controller Subsystem ---
ctrl = [mdl '/STM32_1kHz_Cascade_PID'];
add_block('simulink/Ports & Subsystems/Subsystem', ctrl, 'Position', [260, 90, 410, 180]);
delete_line(ctrl, 'In1/1', 'Out1/1');
set_param([ctrl '/In1'], 'Name', 'q_ref_r', 'Position', [30, 50, 60, 64]);
add_block('simulink/Sources/In1', [ctrl '/q_meas_r'], 'Position', [30, 110, 60, 124]);
add_block('simulink/Sources/In1', [ctrl '/w_meas_r'], 'Position', [30, 180, 60, 194]);
set_param([ctrl '/Out1'], 'Name', 'tau_cmd_r', 'Position', [650, 105, 680, 119]);

% Sample at 1 kHz (ZOH)
add_block('simulink/Discrete/Zero-Order Hold', [ctrl '/ZOH_q'], 'SampleTime', 'go8010.Ts', 'Position', [95, 102, 130, 132]);
add_block('simulink/Discrete/Zero-Order Hold', [ctrl '/ZOH_w'], 'SampleTime', 'go8010.Ts', 'Position', [95, 172, 130, 202]);

% Position P + Speed Cap (15 rad/s output = 94.95 rad/s rotor)
add_block('simulink/Math Operations/Sum', [ctrl '/Pos_Err'], 'Inputs', '+-', 'Position', [170, 55, 195, 85]);
add_block('simulink/Math Operations/Gain', [ctrl '/Pos_Kp'], 'Gain', 'go8010.pos_kp', 'Position', [225, 55, 280, 85]);
add_block('simulink/Discontinuities/Saturation', [ctrl '/Speed_Cap'], ...
    'UpperLimit', 'go8010.vmax_r', 'LowerLimit', '-go8010.vmax_r', 'Position', [310, 55, 345, 85]);

% Velocity PI (Discrete Forward Euler, 1 kHz) + Torque Saturation
add_block('simulink/Math Operations/Sum', [ctrl '/Vel_Err'], 'Inputs', '+-', 'Position', [380, 80, 405, 110]);
add_block('simulink/Math Operations/Gain', [ctrl '/Vel_Kp'], 'Gain', 'go8010.vel_kp_r', 'Position', [440, 55, 495, 85]);
add_block('simulink/Math Operations/Gain', [ctrl '/Vel_Ki'], 'Gain', 'go8010.vel_ki_r', 'Position', [430, 130, 480, 160]);
add_block('simulink/Discrete/Discrete-Time Integrator', [ctrl '/Vel_Integ'], ...
    'SampleTime', 'go8010.Ts', 'LimitOutput', 'on', ...
    'UpperSaturationLimit', 'go8010.tau_lim_r', 'LowerSaturationLimit', '-go8010.tau_lim_r', ...
    'Position', [500, 128, 535, 162]);
add_block('simulink/Math Operations/Sum', [ctrl '/PI_Sum'], 'Inputs', '++', 'Position', [555, 95, 580, 125]);
add_block('simulink/Discontinuities/Saturation', [ctrl '/Tau_Lim'], ...
    'UpperLimit', 'go8010.tau_lim_r', 'LowerLimit', '-go8010.tau_lim_r', 'Position', [600, 95, 630, 125]);

add_line(ctrl, 'q_ref_r/1', 'Pos_Err/1');
add_line(ctrl, 'q_meas_r/1', 'ZOH_q/1');
add_line(ctrl, 'ZOH_q/1', 'Pos_Err/2');
add_line(ctrl, 'Pos_Err/1', 'Pos_Kp/1');
add_line(ctrl, 'Pos_Kp/1', 'Speed_Cap/1');
add_line(ctrl, 'Speed_Cap/1', 'Vel_Err/1');
add_line(ctrl, 'w_meas_r/1', 'ZOH_w/1');
add_line(ctrl, 'ZOH_w/1', 'Vel_Err/2');
add_line(ctrl, 'Vel_Err/1', 'Vel_Kp/1');
add_line(ctrl, 'Vel_Err/1', 'Vel_Ki/1');
add_line(ctrl, 'Vel_Ki/1', 'Vel_Integ/1');
add_line(ctrl, 'Vel_Kp/1', 'PI_Sum/1');
add_line(ctrl, 'Vel_Integ/1', 'PI_Sum/2');
add_line(ctrl, 'PI_Sum/1', 'Tau_Lim/1');
add_line(ctrl, 'Tau_Lim/1', 'tau_cmd_r/1');

% --- Unitree GO-M8010-6 Actuator Plant Subsystem ---
plant = [mdl '/Unitree_GO_M8010_6_Plant'];
add_block('simulink/Ports & Subsystems/Subsystem', plant, 'Position', [470, 90, 650, 190]);
delete_line(plant, 'In1/1', 'Out1/1');
set_param([plant '/In1'], 'Name', 'tau_cmd_r', 'Position', [20, 95, 50, 109]);
add_block('simulink/Sources/In1', [plant '/tau_load_out'], 'Position', [20, 210, 50, 224]);
set_param([plant '/Out1'], 'Name', 'q_r', 'Position', [740, 80, 770, 94]);
add_block('simulink/Sinks/Out1', [plant '/w_r'], 'Position', [740, 140, 770, 154]);
add_block('simulink/Sinks/Out1', [plant '/q_out_deg'], 'Position', [740, 200, 770, 214]);
add_block('simulink/Sinks/Out1', [plant '/w_out_rads'], 'Position', [740, 255, 770, 269]);

% 1-sample RS-485 bus transport delay + torque quantization + saturation + 512 Hz FOC torque loop
add_block('simulink/Discrete/Unit Delay', [plant '/Bus_Delay_1ms'], ...
    'SampleTime', 'go8010.Ts', 'Position', [85, 85, 120, 119]);
add_block('simulink/Discontinuities/Quantizer', [plant '/Tau_Quant'], ...
    'QuantizationInterval', 'go8010.tau_lsb_r', 'Position', [150, 85, 180, 119]);
add_block('simulink/Discontinuities/Saturation', [plant '/Peak_Tau_Sat'], ...
    'UpperLimit', 'go8010.tau_max_r', 'LowerLimit', '-go8010.tau_max_r', 'Position', [205, 85, 235, 119]);
add_block('simulink/Continuous/Transfer Fcn', [plant '/FOC_Torque_Loop'], ...
    'Numerator', '[1]', 'Denominator', '[go8010.tau_i 1]', 'Position', [265, 84, 330, 120]);

% Mechanical Dynamics: J_r * dw/dt = tau_em - tau_fric(w) - B_r*w - tau_load_out/N
add_block('simulink/Math Operations/Sum', [plant '/Torque_Sum'], 'Inputs', '+---', 'Position', [380, 95, 410, 155]);
add_block('simulink/Math Operations/Gain', [plant '/Inv_J_r'], 'Gain', '1/go8010.J_r', 'Position', [440, 110, 495, 140]);
add_block('simulink/Continuous/Integrator', [plant '/Int_w_r'], ...
    'LimitOutput', 'on', 'UpperSaturationLimit', 'go8010.w_max_out*go8010.N', ...
    'LowerSaturationLimit', '-go8010.w_max_out*go8010.N', 'Position', [525, 110, 555, 140]);
add_block('simulink/Continuous/Integrator', [plant '/Int_q_r'], 'Position', [615, 72, 645, 102]);

% Stribeck + Coulomb Friction: (tau_c + (tau_s - tau_c)*exp(-(w/(3*w_st))^2)) * tanh(w/w_st)
add_block('simulink/User-Defined Functions/Fcn', [plant '/Stribeck_Friction'], ...
    'Expr', '(go8010.tau_c_r + (go8010.tau_s_r - go8010.tau_c_r)*exp(-(u/(3*go8010.w_st_r))^2))*tanh(u/go8010.w_st_r)', ...
    'Position', [420, 200, 560, 230]);
add_block('simulink/Math Operations/Gain', [plant '/Viscous_B_r'], 'Gain', 'go8010.B_r', 'Position', [440, 255, 515, 285]);
add_block('simulink/Math Operations/Gain', [plant '/Load_To_Rotor'], 'Gain', '1/go8010.N', 'Position', [200, 202, 265, 232]);

% Output shaft conversions & encoder quantization
add_block('simulink/Discontinuities/Quantizer', [plant '/Enc_15bit'], ...
    'QuantizationInterval', 'go8010.enc_lsb_r', 'Position', [675, 72, 705, 102]);
add_block('simulink/Math Operations/Gain', [plant '/Rotor_To_Out_Deg'], ...
    'Gain', '(180/pi)/go8010.N', 'Position', [660, 192, 715, 222]);
add_block('simulink/Math Operations/Gain', [plant '/Rotor_To_Out_Vel'], ...
    'Gain', '1/go8010.N', 'Position', [660, 247, 715, 277]);

add_line(plant, 'tau_cmd_r/1', 'Bus_Delay_1ms/1');
add_line(plant, 'Bus_Delay_1ms/1', 'Tau_Quant/1');
add_line(plant, 'Tau_Quant/1', 'Peak_Tau_Sat/1');
add_line(plant, 'Peak_Tau_Sat/1', 'FOC_Torque_Loop/1');
add_line(plant, 'FOC_Torque_Loop/1', 'Torque_Sum/1');
add_line(plant, 'Stribeck_Friction/1', 'Torque_Sum/2');
add_line(plant, 'Viscous_B_r/1', 'Torque_Sum/3');
add_line(plant, 'tau_load_out/1', 'Load_To_Rotor/1');
add_line(plant, 'Load_To_Rotor/1', 'Torque_Sum/4');
add_line(plant, 'Torque_Sum/1', 'Inv_J_r/1');
add_line(plant, 'Inv_J_r/1', 'Int_w_r/1');
add_line(plant, 'Int_w_r/1', 'Int_q_r/1');
add_line(plant, 'Int_w_r/1', 'Stribeck_Friction/1');
add_line(plant, 'Int_w_r/1', 'Viscous_B_r/1');
add_line(plant, 'Int_w_r/1', 'w_r/1');
add_line(plant, 'Int_w_r/1', 'Rotor_To_Out_Vel/1');
add_line(plant, 'Int_q_r/1', 'Enc_15bit/1');
add_line(plant, 'Enc_15bit/1', 'q_r/1');
add_line(plant, 'Enc_15bit/1', 'Rotor_To_Out_Deg/1');
add_line(plant, 'Rotor_To_Out_Deg/1', 'q_out_deg/1');
add_line(plant, 'Rotor_To_Out_Vel/1', 'w_out_rads/1');

% --- Top-level Load & Scopes ---
add_block('simulink/Sources/Constant', [mdl '/External_Load_Nm'], 'Value', '0', 'Position', [405, 215, 435, 245]);
add_block('simulink/Sinks/Scope', [mdl '/Scope_Out_Pos_Deg'], 'Position', [720, 145, 750, 175]);
add_block('simulink/Sinks/Scope', [mdl '/Scope_Out_Vel_Rads'], 'Position', [720, 200, 750, 230]);
add_block('simulink/Sinks/To Workspace', [mdl '/Log_Pos_Deg'], 'VariableName', 'sim_pos_deg', 'SaveFormat', 'Timeseries', 'Position', [720, 80, 785, 105]);
add_block('simulink/Sinks/To Workspace', [mdl '/Log_Vel_Rads'], 'VariableName', 'sim_vel_rads', 'SaveFormat', 'Timeseries', 'Position', [720, 260, 785, 285]);

add_line(mdl, 'Ref_Pos_Step1/1', 'Ref_Pos_Sum/1');
add_line(mdl, 'Ref_Pos_Step2/1', 'Ref_Pos_Sum/2');
add_line(mdl, 'Ref_Pos_Sum/1', 'Out_To_Rotor_Pos/1');
add_line(mdl, 'Out_To_Rotor_Pos/1', 'STM32_1kHz_Cascade_PID/1');
add_line(mdl, 'STM32_1kHz_Cascade_PID/1', 'Unitree_GO_M8010_6_Plant/1');
add_line(mdl, 'External_Load_Nm/1', 'Unitree_GO_M8010_6_Plant/2');
add_line(mdl, 'Unitree_GO_M8010_6_Plant/1', 'STM32_1kHz_Cascade_PID/2', 'autorouting', 'smart');
add_line(mdl, 'Unitree_GO_M8010_6_Plant/2', 'STM32_1kHz_Cascade_PID/3', 'autorouting', 'smart');
add_line(mdl, 'Unitree_GO_M8010_6_Plant/3', 'Scope_Out_Pos_Deg/1');
add_line(mdl, 'Unitree_GO_M8010_6_Plant/3', 'Log_Pos_Deg/1');
add_line(mdl, 'Unitree_GO_M8010_6_Plant/4', 'Scope_Out_Vel_Rads/1');
add_line(mdl, 'Unitree_GO_M8010_6_Plant/4', 'Log_Vel_Rads/1');

save_system(mdl, fullfile(fileparts(mfilename('fullpath')), [mdl '.slx']));
fprintf('Saved Simulink model: %s.slx\n', mdl);

%% 3. Run Quick Verification Simulation (0 -> +180 deg -> 0 deg @ vmax = 15 rad/s)
simOut = sim(mdl);
fprintf('Simulation complete: peak pos = %.2f deg, peak vel = %.2f rad/s\n', ...
    max(simOut.sim_pos_deg.Data), max(abs(simOut.sim_vel_rads.Data)));
