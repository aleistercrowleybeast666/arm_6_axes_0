; HEADER_BLOCK_START
; BambuStudio 02.04.00.70
; model printing time: 21m 8s; total estimated time: 39m 30s
; total layer number: 100
; total filament length [mm] : 1177.20
; total filament volume [cm^3] : 2831.51
; total filament weight [g] : 2.94
; filament_density: 1.04
; filament_diameter: 1.75
; max_z_height: 20.00
; filament: 1
; HEADER_BLOCK_END

; CONFIG_BLOCK_START
; accel_to_decel_enable = 0
; accel_to_decel_factor = 50%
; activate_air_filtration = 0
; additional_cooling_fan_speed = 0
; apply_scarf_seam_on_circles = 1
; apply_top_surface_compensation = 0
; auto_disable_filter_on_overheat = 0
; auxiliary_fan = 1
; avoid_crossing_wall_includes_support = 0
; bed_custom_model = 
; bed_custom_texture = 
; bed_exclude_area = 
; bed_temperature_formula = by_first_filament
; before_layer_change_gcode = 
; best_object_pos = 0.5,0.5
; bottom_color_penetration_layers = 3
; bottom_shell_layers = 3
; bottom_shell_thickness = 0
; bottom_surface_pattern = monotonic
; bridge_angle = 0
; bridge_flow = 1
; bridge_no_support = 0
; bridge_speed = 50
; brim_object_gap = 0.1
; brim_type = auto_brim
; brim_width = 5
; chamber_temperatures = 60
; change_filament_gcode = ;===== machine: H2S filament_change =====\n;===== date: 2025/10/31 =====\n\nM993 A2 B2 C2 ; nozzle cam detection allow status save.\nM993 A0 B0 C0 ; nozzle cam detection not allowed.\n\n{if (filament_type[next_extruder] == "PLA") ||  (filament_type[next_extruder] == "PETG")\n ||  (filament_type[next_extruder] == "PLA-CF")  ||  (filament_type[next_extruder] == "PETG-CF")}\nM1015.4 S1 K0 ;disable E air printing detect\n{else}\nM1015.4 S0 ; disable E air printing detect\n{endif}\n\nM620 S[next_extruder]A\nM1002 gcode_claim_action : 4\nM204 S9000\n\nG1 Z{max_layer_z + 3.0} F1200\n\nM400\nM106 P1 S0\nM106 P2 S0\n\n{if toolchange_count == 2}\n; get travel path for change filament\n;M620.1 X[travel_point_1_x] Y[travel_point_1_y] F21000 P0\n;M620.1 X[travel_point_2_x] Y[travel_point_2_y] F21000 P1\n;M620.1 X[travel_point_3_x] Y[travel_point_3_y] F21000 P2\n{endif}\n\nM620.10 A0 F{flush_volumetric_speeds[current_extruder]/2.4053*60} L[flush_length] H{nozzle_diameter[current_extruder]} T{flush_temperatures[current_extruder]} P[old_filament_temp] S1\nM620.10 A1 F{flush_volumetric_speeds[next_extruder]/2.4053*60} L[flush_length] H{nozzle_diameter[next_extruder]} T{flush_temperatures[next_extruder]} P[new_filament_temp] S1\n\n{if long_retraction_when_cut}\nM620.11 P1 I[current_extruder] E-{retraction_distance_when_cut} F{max((flush_volumetric_speeds[current_extruder]/2.4053*60), 200)}\n{else}\nM620.11 P0 I[current_extruder] E0\n{endif}\n\n\n{if filament_type[current_extruder] == "TPU" || filament_type[next_extruder] == "TPU"}\nM620.11 H2 C331\n{else}\nM620.11 H0\n{endif}\n\nT[next_extruder]\n\n\n; VFLUSH_START\n\n{if flush_length>41.5}\n;VG1 E41.5 F{min(old_filament_e_feedrate,new_filament_e_feedrate)}\n;VG1 E{flush_length-41.5} F{new_filament_e_feedrate}\n{else}\n;VG1 E{flush_length} F{min(old_filament_e_feedrate,new_filament_e_feedrate)}\n{endif}\n\nSYNC T{ceil(flush_length / 125) * 5}\n\n; VFLUSH_END\n\nM1002 set_filament_type:{filament_type[next_extruder]}\n\nM400\nM83\n{if next_extruder < 255}\n\nM620.10 R{retract_length_toolchange[filament_map[next_extruder]-1]}\nM628 S0\n;VM109 S[new_filament_temp]\n\nM629\nM400\n\nM983.3 F{filament_max_volumetric_speed[next_extruder]/2.4} A0.4 R{retract_length_toolchange[filament_map[next_extruder]-1]}\n\nM400\n{if wipe_avoid_perimeter}\nG1 Y320 F30000\nG1 X{wipe_avoid_pos_x} F30000\n{endif}\nG1 Y295 F30000\nG1 Y265 F18000\nG1 Z{max_layer_z + 3.0} F3000\n{if layer_z <= (initial_layer_print_height + 0.001)}\nM204 S[initial_layer_acceleration]\n{else}\nM204 S[default_acceleration]\n{endif}\n{else}\nG1 X[x_after_toolchange] Y[y_after_toolchange] Z[z_after_toolchange] F12000\n{endif}\nM621 S[next_extruder]A\n\nM993 A3 B3 C3 ; nozzle cam detection allow status restore.\n\n{if (filament_type[next_extruder] == "PLA") ||  (filament_type[next_extruder] == "PETG")\n ||  (filament_type[next_extruder] == "PLA-CF")  ||  (filament_type[next_extruder] == "PETG-CF")}\nM1015.4 S1 K1 H[nozzle_diameter] ;enable E air printing detect\n{else}\nM1015.4 S0 ; disable E air printing detect\n{endif}\n\nM620.6 I[next_extruder] W1 ;enable ams air printing detect\nM1002 gcode_claim_action : 0\n
; circle_compensation_manual_offset = 0
; circle_compensation_speed = 200
; close_fan_the_first_x_layers = 3
; compatible_printers_condition = 
; complete_print_exhaust_fan_speed = 70
; cool_plate_temp = 0
; cool_plate_temp_initial_layer = 0
; cooling_filter_enabled = 0
; counter_coef_1 = 0
; counter_coef_2 = 0.008
; counter_coef_3 = -0.041
; counter_limit_max = 0.033
; counter_limit_min = -0.035
; curr_bed_type = Textured PEI Plate
; default_acceleration = 10000
; default_filament_colour = ""
; default_filament_profile = "Bambu PLA Basic @BBL H2S"
; default_jerk = 0
; default_nozzle_volume_type = Standard
; default_print_profile = 0.20mm Standard @BBL H2S
; deretraction_speed = 30
; detect_floating_vertical_shell = 1
; detect_narrow_internal_solid_infill = 1
; detect_overhang_wall = 1
; detect_thin_wall = 0
; diameter_limit = 50
; different_settings_to_system = ;;
; draft_shield = disabled
; during_print_exhaust_fan_speed = 70
; elefant_foot_compensation = 0.15
; embedding_wall_into_infill = 0
; enable_arc_fitting = 1
; enable_circle_compensation = 0
; enable_height_slowdown = 0
; enable_long_retraction_when_cut = 2
; enable_overhang_bridge_fan = 1
; enable_overhang_speed = 1
; enable_pre_heating = 0
; enable_pressure_advance = 0
; enable_prime_tower = 1
; enable_support = 0
; enable_wrapping_detection = 0
; enforce_support_layers = 0
; eng_plate_temp = 110
; eng_plate_temp_initial_layer = 110
; ensure_vertical_shell_thickness = enabled
; exclude_object = 1
; extruder_ams_count = 
; extruder_clearance_dist_to_rod = 56
; extruder_clearance_height_to_lid = 187
; extruder_clearance_height_to_rod = 33
; extruder_clearance_max_radius = 81
; extruder_colour = #018001
; extruder_max_nozzle_count = 1
; extruder_nozzle_stats = 
; extruder_offset = 0x0
; extruder_printable_area = 
; extruder_type = Direct Drive
; extruder_variant_list = "Direct Drive Standard,Direct Drive High Flow"
; fan_cooling_layer_time = 30
; fan_direction = left
; fan_max_speed = 40
; fan_min_speed = 10
; filament_adaptive_volumetric_speed = 0
; filament_adhesiveness_category = 500
; filament_change_length = 10
; filament_change_length_nc = 10
; filament_colour = #00AE42
; filament_cooling_before_tower = 10
; filament_cost = 39.99
; filament_density = 1.04
; filament_diameter = 1.75
; filament_end_gcode = "; filament end gcode \n"
; filament_extruder_variant = "Direct Drive Standard"
; filament_flow_ratio = 0.94
; filament_flush_temp = 0
; filament_flush_volumetric_speed = 0
; filament_ids = GFC00
; filament_is_support = 0
; filament_map = 1
; filament_map_2 = 0
; filament_map_mode = Auto For Flush
; filament_max_volumetric_speed = 20
; filament_minimal_purge_on_wipe_tower = 15
; filament_notes = 
; filament_nozzle_map = 0
; filament_pre_cooling_temperature = 0
; filament_pre_cooling_temperature_nc = 0
; filament_prime_volume = 45
; filament_prime_volume_nc = 60
; filament_printable = 3
; filament_ramming_travel_time = 0
; filament_ramming_travel_time_nc = 0
; filament_ramming_volumetric_speed = -1
; filament_ramming_volumetric_speed_nc = -1
; filament_retract_length_nc = 14
; filament_retraction_length = 0.4
; filament_scarf_gap = 0%
; filament_scarf_height = 10%
; filament_scarf_length = 10
; filament_scarf_seam_type = none
; filament_self_index = 1,1
; filament_settings_id = "Bambu PC @BBL H2S"
; filament_shrink = 100%
; filament_soluble = 0
; filament_start_gcode = "; filament start gcode\n"
; filament_type = PC
; filament_velocity_adaptation_factor = 1
; filament_vendor = "Bambu Lab"
; filament_volume_map = 0
; filament_wipe = 1
; filament_wipe_distance = 1
; filament_z_hop_types = Spiral Lift
; filename_format = {input_filename_base}_{filament_type[0]}_{print_time}.gcode
; fill_multiline = 1
; filter_out_gap_fill = 0
; first_layer_print_sequence = 0
; first_x_layer_fan_speed = 0
; flush_into_infill = 0
; flush_into_objects = 0
; flush_into_support = 1
; flush_multiplier = 1
; flush_volumes_matrix = 0,280,280,280,280,0,280,280,280,280,0,280,280,280,280,0
; flush_volumes_vector = 140,140,140,140,140,140,140,140
; full_fan_speed_layer = 0
; fuzzy_skin = none
; fuzzy_skin_point_distance = 0.8
; fuzzy_skin_thickness = 0.3
; gap_infill_speed = 250
; gcode_add_line_number = 0
; gcode_flavor = marlin
; grab_length = 0
; group_algo_with_time = 0
; has_scarf_joint_seam = 0
; head_wrap_detect_zone = 
; hole_coef_1 = 0
; hole_coef_2 = -0.008
; hole_coef_3 = 0.23415
; hole_limit_max = 0.22
; hole_limit_min = 0.088
; hot_plate_temp = 110
; hot_plate_temp_initial_layer = 110
; hotend_cooling_rate = 2
; hotend_heating_rate = 2
; impact_strength_z = 9
; independent_support_layer_height = 1
; infill_combination = 0
; infill_direction = 45
; infill_instead_top_bottom_surfaces = 0
; infill_jerk = 9
; infill_lock_depth = 1
; infill_rotate_step = 0
; infill_shift_step = 0.4
; infill_wall_overlap = 15%
; inherits_group = ;;
; initial_layer_acceleration = 500
; initial_layer_flow_ratio = 1
; initial_layer_infill_speed = 105
; initial_layer_jerk = 9
; initial_layer_line_width = 0.5
; initial_layer_print_height = 0.2
; initial_layer_speed = 50
; initial_layer_travel_acceleration = 6000
; inner_wall_acceleration = 0
; inner_wall_jerk = 9
; inner_wall_line_width = 0.45
; inner_wall_speed = 300
; interface_shells = 0
; interlocking_beam = 0
; interlocking_beam_layer_count = 2
; interlocking_beam_width = 0.8
; interlocking_boundary_avoidance = 2
; interlocking_depth = 2
; interlocking_orientation = 22.5
; internal_bridge_support_thickness = 0.8
; internal_solid_infill_line_width = 0.42
; internal_solid_infill_pattern = zig-zag
; internal_solid_infill_speed = 250
; ironing_direction = 45
; ironing_flow = 25%
; ironing_inset = 0.21
; ironing_pattern = zig-zag
; ironing_spacing = 0.15
; ironing_speed = 20
; ironing_type = no ironing
; is_infill_first = 0
; layer_change_gcode = ; layer num/total_layer_count: {layer_num+1}/[total_layer_count]\n; update layer progress\nM73 L{layer_num+1}\nM991 S0 P{layer_num} ;notify layer change
; layer_height = 0.2
; line_width = 0.42
; locked_skeleton_infill_pattern = zigzag
; locked_skin_infill_pattern = crosszag
; long_retractions_when_cut = 0
; long_retractions_when_ec = 0
; machine_end_gcode = ;===== date: 2025/02/05 =====================\n;===== H2S =====================\nG392 S0 ;turn off nozzle clog detect\nM993 A0 B0 C0 ; nozzle cam detection not allowed.\n\n{if timelapse_type == 2}\nM991 S0 P-1 ;end timelapse immediately\n{endif}\nM400 ; wait for buffer to clear\nG92 E0 ; zero the extruder\nG1 E-0.8 F1800 ; retract\nG1 Z{max_layer_z + 0.5} F900 ; lower z a little\n\nG90\nG150.3\n\n{if timelapse_type == 1}\nM991 S0 P-1 ;end timelapse at safe pos\n{endif}\n\nM141 S0 ; turn off chamber heating\nM140 S0 ; turn off bed\nM106 S0 ; turn off fan\nM106 P2 S0 ; turn off remote part cooling fan\nM106 P3 S0 ; turn off chamber cooling fan\n\n; pull back filament to AMS\nM620 S65535\nT65535\nG150.2\nM621 S65535\n\nG150.3\n\nM104 S0; turn off hotend\n\nM400 ; wait all motion done\nM17 S\nM17 Z0.4 ; lower z motor current to reduce impact if there is something in the bottom\n{if (max_layer_z + 100.0) < 320}\n    G1 Z{max_layer_z + 100.0} F600\n    G1 Z{max_layer_z +98.0}\n{else}\n    G1 Z320 F600\n    G1 Z320\n{endif}\nM400 P100\nM17 R ; restore z current\n\nM220 S100  ; Reset feedrate magnitude\nM201.2 K1.0 ; Reset acc magnitude\nM73.2   R1.0 ;Reset left time magnitude\nM1002 set_gcode_claim_speed_level : 0\n\nM1015.4 S0 K0 ;disable air printing detect\n;=====printer finish  sound=========\nM17\nM400 S1\nM1006 S1\nM1006 A53 B10 L99 C53 D10 M99 E53 F10 N99 \nM1006 A57 B10 L99 C57 D10 M99 E57 F10 N99 \nM1006 A0 B15 L0 C0 D15 M0 E0 F15 N0 \nM1006 A53 B10 L99 C53 D10 M99 E53 F10 N99 \nM1006 A57 B10 L99 C57 D10 M99 E57 F10 N99 \nM1006 A0 B15 L0 C0 D15 M0 E0 F15 N0 \nM1006 A48 B10 L99 C48 D10 M99 E48 F10 N99 \nM1006 A0 B15 L0 C0 D15 M0 E0 F15 N0 \nM1006 A60 B10 L99 C60 D10 M99 E60 F10 N99 \nM1006 W\n;=====printer finish  sound=========\nM400\nM18\n\n
; machine_hotend_change_time = 0
; machine_load_filament_time = 29
; machine_max_acceleration_e = 5000,5000
; machine_max_acceleration_extruding = 20000,20000
; machine_max_acceleration_retracting = 5000,5000
; machine_max_acceleration_travel = 9000,9000
; machine_max_acceleration_x = 20000,20000
; machine_max_acceleration_y = 20000,20000
; machine_max_acceleration_z = 500,500
; machine_max_jerk_e = 2.5,2.5
; machine_max_jerk_x = 9,9
; machine_max_jerk_y = 9,9
; machine_max_jerk_z = 3,3
; machine_max_speed_e = 30,30
; machine_max_speed_x = 1000,1000
; machine_max_speed_y = 1000,1000
; machine_max_speed_z = 30,30
; machine_min_extruding_rate = 0
; machine_min_travel_rate = 0
; machine_pause_gcode = M400 U1
; machine_prepare_compensation_time = 260
; machine_start_gcode = ;===== machine: H2S =========================\n;===== date: 2025/08/06 =====================\n\nM993 A0 B0 C0 ; nozzle cam detection not allowed.\n\nM400\n;M73 P99\n\n;=====printer start sound ===================\nM17\nM400 S1\nM1006 S1\nM1006 A53 B9 L99 C53 D9 M99 E53 F9 N99 \nM1006 A56 B9 L99 C56 D9 M99 E56 F9 N99 \nM1006 A61 B9 L99 C61 D9 M99 E61 F9 N99 \nM1006 A53 B9 L99 C53 D9 M99 E53 F9 N99 \nM1006 A56 B9 L99 C56 D9 M99 E56 F9 N99 \nM1006 A61 B18 L99 C61 D18 M99 E61 F18 N99 \nM1006 W\n;=====printer start sound ===================\n\n;===== reset machine status =================\nM204 S10000\nM630 S0 P0\n\nG90\nM17 D ; reset motor current to default\nM960 S5 P1 ; turn on logo lamp\nG90\nM220 S100 ;Reset Feedrate\nM221 S100 ;Reset Flowrate\nM73.2   R1.0 ;Reset left time magnitude\nG29.1 Z{+0.0} ; clear z-trim value first\nM983.1 M1 \nM901 D4\nM481 S0 ; turn off cutter pos comp\n;===== reset machine status =================\n\nM620 M ;enable remap\n\n;===== avoid end stop =================\nG91\nG380 S2 Z22 F1200\nG380 S2 Z-12 F1200\nG90\n;===== avoid end stop =================\n\n;==== set airduct mode ==== \n\n{if (overall_chamber_temperature >= 40)}\n\n    M145 P1 ; set airduct mode to heating mode for heating\n    M106 P2 S0 ; turn off auxiliary fan\n    M106 P3 S0 ; turn off chamber fan\n\n{else}\n    M145 P0 ; set airduct mode to cooling mode for cooling\n    M106 P2 S178 ; turn on auxiliary fan for cooling\n    M106 P3 S127 ; turn on chamber fan for cooling\n    M140 S0 ; stop heatbed from heating\n\n    M1002 gcode_claim_action : 29\n    M191 S0 ; wait for chamber temp\n    M106 P2 S0 ; turn off auxiliary fan\n    {if (min_vitrification_temperature <= 50)}\n        {if (nozzle_diameter == 0.2)}\n            M142 P1 R30 S35 T40 U0.3 V0.5 W0.8 O40 ; set PLA/TPU ND0.2 chamber autocooling\n        {else}\n            M142 P1 R30 S40 T45 U0.3 V0.5 W0.8 O45; set PLA/TPU ND0.4 chamber autocooling\n        {endif}\n    {else}\n        {if (!is_all_bbl_filament)}\n            M142 P1 R35 S40 T45 U0.3 V0.5 W0.8 O45 L1 ; set third-party PETG chamber autocooling\n        {else}\n            {if (nozzle_diameter == 0.2)}\n                M142 P1 R35 S45 T50 U0.3 V0.5 W0.8 O50 L1 ; set PETG ND0.2 chamber autocooling\n            {else}\n                M142 P1 R35 S50 T55 U0.3 V0.5 W0.8 O55 L1 ; set PETG ND0.4 chamber autocooling\n            {endif}\n        {endif}\n    {endif}\n{endif}\n;==== set airduct mode ==== \n\n;===== start to heat heatbed & hotend==========\n\n    M1002 set_filament_type:{filament_type[initial_no_support_extruder]}\n\n    M104 S140\n    M140 S[bed_temperature_initial_layer_single]\n\n    ;===== set chamber temperature ==========\n    {if (overall_chamber_temperature >= 40)}\n        M145 P1 ; set airduct mode to heating mode\n        M141 S[overall_chamber_temperature] ; Let Chamber begin to heat\n    {endif}\n    ;===== set chamber temperature ==========\n\n;===== start to heat heatbead & hotend==========\n\n;====== cog noise reduction=================\nM982.2 S1 ; turn on cog noise reduction\n\n;===== first homing start =====\nM1002 gcode_claim_action : 13\n\nG28 X T300\n\nG150.3 F18000\nT1000 O0 ;Preventing 3D Print Misalignment After Laser Operations\n\nG150.1 F18000 ; wipe mouth to avoid filament stick to heatbed\nG150.3 F18000\nM400 P200\nM972 S24 P0 T2000\n{if curr_bed_type=="Textured PEI Plate"}\nM972 S26 P0 C0\n{else}\nM972 S36 P0 C0 X1\n{endif}\nM972 S35 P0 C0\nM972 S41 P0 T5000; trash can anti-collision\n\nG90\nG1 X170 Y160 F30000\n\nG28 Z P0 T250\n\n;===== first homing end =====\n\nM400\n;M73 P99\n\n;===== detection start =====\n\n    \n    M104 S{nozzle_temperature_initial_layer[initial_no_support_extruder]-80} ; rise temp in advance\n\n    M972 S19 P0 C0 ; heatbed detection\n\n    M972 S31 P0 T5000; Toolhead camera detection\n    M972 S34 P0 T5000; Plate offset detection\n;===== detection end =====\n\nM400\n;M73 P99\n\n;===== prepare print temperature and material ==========\nM400\nM211 X0 Y0 Z0 ;turn off soft endstop\nM975 S1 ; turn on input shaping\n\nG29.2 S0 ; avoid invalid abl data\n\nM620.10 A0 F{flush_volumetric_speeds[initial_no_support_extruder]/2.4053*60} H{nozzle_diameter[initial_no_support_extruder]} T{flush_temperatures[initial_no_support_extruder]} P{nozzle_temperature_initial_layer[initial_no_support_extruder]} S1\nM620.10 A1 F{flush_volumetric_speeds[initial_no_support_extruder]/2.4053*60} H{nozzle_diameter[initial_no_support_extruder]} T{flush_temperatures[initial_no_support_extruder]} P{nozzle_temperature_initial_layer[initial_no_support_extruder]} S1\n\nM620.11 P0 I[initial_no_support_extruder] E0\n\nM620 S[initial_no_support_extruder]A   ; switch material if AMS exist\nM1002 gcode_claim_action : 4\nM1002 set_filament_type:UNKNOWN\nM400\nT[initial_no_support_extruder]\nM400\nM628 S0\nM629\nM400\nM1002 set_filament_type:{filament_type[initial_no_support_extruder]}\nM621 S[initial_no_support_extruder]A\n\nM104 S{nozzle_temperature_initial_layer[initial_no_support_extruder]}\nM400\nM106 P1 S0\n\nG29.2 S1\n;===== prepare print temperature and material ==========\n\nM400\n;M73 P99\n\n;===== auto extrude cali start =========================\nM975 S1\nM1002 judge_flag extrude_cali_flag\n\nM622 J0\n    M983.3 F{filament_max_volumetric_speed[initial_no_support_extruder]/2.4} A0.4 ; cali dynamic extrusion compensation\nM623\n\nM622 J1\n    M1002 set_filament_type:{filament_type[initial_no_support_extruder]}\n    M1002 gcode_claim_action : 8\n\n    M109 S{nozzle_temperature[initial_no_support_extruder]}\n\n    G90\n    M83\n    M983.3 F{filament_max_volumetric_speed[initial_no_support_extruder]/2.4} A0.4 ; cali dynamic extrusion compensation\n\n    M400\n    M106 P1 S255\n    M400 S5\n    M106 P1 S0\n    G150.3\nM623\n\nM622 J2\n    M1002 set_filament_type:{filament_type[initial_no_support_extruder]}\n    M1002 gcode_claim_action : 8\n\n    M109 S{nozzle_temperature[initial_no_support_extruder]}\n\n    G90\n    M83\n    M983.3 F{filament_max_volumetric_speed[initial_no_support_extruder]/2.4} A0.4 ; cali dynamic extrusion compensation\n\n    M400\n    M106 P1 S255\n    M400 S5\n    M106 P1 S0\n    G150.3\nM623\n\n;===== auto extrude cali end =========================\n\n{if filament_type[initial_no_support_extruder] == "TPU"}\n    G150.2\n    G150.1\n    G150.2\n    G150.1\n    G150.2\n    G150.1\n{else}\n    M106 P1 S0\n    M400 S2\n    M83\n    G1 E45 F{filament_max_volumetric_speed[initial_no_support_extruder]/2.4053*60}\n    G1 E-3 F1800\n    M400 P500\n    G150.2\n    G150.1\n{endif}\n\nG91\nG1 Y-16 F12000 ; move away from the trash bin\nG90\n\nM400\n;M73 P99\n\n;===== wipe right nozzle start =====\n\nM1002 gcode_claim_action : 14\n    G150 T{nozzle_temperature_initial_layer[initial_no_support_extruder]}\n    {if (overall_chamber_temperature >= 40)}\n        G150 T{nozzle_temperature_initial_layer[initial_no_support_extruder] - 80}\n    {endif}\nM106 S255 ; turn on fan to cool the nozzle\n\n;===== wipe left nozzle end =====\n\nM400\n;M73 P99\n\n{if (overall_chamber_temperature >= 40)}\n    M1002 gcode_claim_action : 49\n    M191 S[overall_chamber_temperature] ; wait for chamber temp\n{endif}\n\nM400\n;M73 P99\n\n;===== bed leveling ==================================\n\nM1002 judge_flag g29_before_print_flag\n\nM190 S[bed_temperature_initial_layer_single]; ensure bed temp\nM109 S140\nM106 S0 ; turn off fan , too noisy\n\nG91\nG1 Z5 F1200\nG90\nG1 X275 Y300 F30000\n\nM622 J1\n    M1002 gcode_claim_action : 1\n    G29.20 A3\n    G29 A1 O X{first_layer_print_min[0]} Y{first_layer_print_min[1]} I{first_layer_print_size[0]} J{first_layer_print_size[1]}\n    M400\n    M500 ; save cali data\nM623\n    \nM622 J2\n    M1002 gcode_claim_action : 1\n    {if has_tpu_in_first_layer}\n        G29.20 A3\n        G29 A1 O X{first_layer_print_min[0]} Y{first_layer_print_min[1]} I{first_layer_print_size[0]} J{first_layer_print_size[1]}\n    {else}\n        G29.20 A4\n        G29 A2 O X{first_layer_print_min[0]} Y{first_layer_print_min[1]} I{first_layer_print_size[0]} J{first_layer_print_size[1]}\n    {endif}\n    M400\n    M500 ; save cali data\nM623\n\nM622 J0\n    G28\nM623\n\n;===== bed leveling end ================================\n\nM400\n;M73 P99\n\nM141 S[overall_chamber_temperature]\nM104 S{nozzle_temperature_initial_layer[initial_no_support_extruder]}\n\n;===== mech mode sweep start =====\n    M1002 gcode_claim_action : 3\n\n    G90\n    G1 Z5 F1200\n    G1 X187 Y160 F20000\n    T1000\n    M400 P200\n\n    M970.3 Q1 A5 K0 O1\n    M974 Q1 S2 P0\n\n    M970.3 Q0 A5 K0 O1\n    M974 Q0 S2 P0\n\n    M970.2 Q2 K0 W38 Z0.01\n    M974 Q2 S2 P0\n    M500\n\n    M975 S1\n;===== mech mode sweep end =====\n\nM400\n;M73 P99\n\nG150.3 ; move to garbage can to wait for temp\nM1026\n\nM1002 gcode_claim_action : 0\nM400\n;M73 P99\n\n;===== wait temperature reaching the reference value =======\n\nM104 S{nozzle_temperature_initial_layer[initial_no_support_extruder]} ; rise to print tmpr\n\nM140 S[bed_temperature_initial_layer_single] \nM190 S[bed_temperature_initial_layer_single] \n\n    ;========turn off light and fans =============\n    M960 S1 P0 ; turn off laser\n    M960 S2 P0 ; turn off laser\n    M106 S0 ; turn off fan\n    M106 P2 S0 ; turn off big fan\n\n    ;============set motor current==================\n    M400 S1\n\n;===== wait temperature reaching the reference value =======\n\nM400\n;M73 P99\n\n;===== for Textured PEI Plate , lower the nozzle as the nozzle was touching topmost of the texture when homing ==\n    {if curr_bed_type=="Textured PEI Plate"}\n        G29.1 Z{-0.01} ; for Textured PEI Plate\n    {endif}\n    \nG150.1\n\nM975 S1 ; turn on mech mode supression\nM983.4 S1 ; turn on deformation compensation \nG29.2 S1 ; turn on pos comp\nG29.7 S1\n\nG90\nG1 Z5 F1200\nG1 Y295 F30000\nG1 Y265 F18000\n\n;===== nozzle load line ===============================\n    G29.2 S1 ; ensure z comp turn on\n    G90\n    M83\n    G1 Z5 F1200\n    G1 X270 Y-0.5 F60000\n    G28.14\n    G29.2 S0\n    G91\n    G1 Z0.8 F1200\n    G90\n    G1 X250 F60000\n    M109 S{nozzle_temperature_initial_layer[initial_no_support_extruder]}\n    M83\n    G1 E5 F{filament_max_volumetric_speed[initial_no_support_extruder]/2/2.4053*60}\n    G1 X290 E20 F{filament_max_volumetric_speed[initial_no_support_extruder]/2/2.4053*60}\n    G91\n    G3 Z0.4 I1.217 J0 P1 F60000\n    G90\n    M83\n    G29.2 S1 ; ensure z comp turn on\n;===== noozle load line end ===========================\n\nM400\n;M73 P99\n\nM993 A1 B1 C1 ; nozzle cam detection allowed.\n\n\n{if (filament_type[initial_no_support_extruder] == "PLA") ||  (filament_type[initial_no_support_extruder] == "PETG")\n ||  (filament_type[initial_no_support_extruder] == "PLA-CF")  ||  (filament_type[initial_no_support_extruder] == "PETG-CF")}\nM1015.4 S1 K1 H[nozzle_diameter] ;enable E air printing detect\n{else}\nM1015.4 S0 K0 H[nozzle_diameter] ;disable E air printing detect\n{endif}\n\nM620.6 I[initial_no_support_extruder] W1 ;enable ams air printing detect\n\nM211 Z1\nG29.99\n\n{if (filament_type[initial_no_support_extruder] == "TPU")}\nM1015.3 S1;enable tpu clog detect\n{else}\nM1015.3 S0;disable tpu clog detect\n{endif}\n
; machine_switch_extruder_time = 0
; machine_unload_filament_time = 28
; master_extruder_id = 1
; max_bridge_length = 0
; max_layer_height = 0.28
; max_travel_detour_distance = 0
; min_bead_width = 85%
; min_feature_size = 25%
; min_layer_height = 0.08
; minimum_sparse_infill_area = 15
; mmu_segmented_region_interlocking_depth = 0
; mmu_segmented_region_max_width = 0
; no_slow_down_for_cooling_on_outwalls = 0
; nozzle_diameter = 0.4
; nozzle_flush_dataset = 1
; nozzle_height = 4
; nozzle_temperature = 280
; nozzle_temperature_initial_layer = 270
; nozzle_temperature_range_high = 290
; nozzle_temperature_range_low = 260
; nozzle_type = hardened_steel
; nozzle_volume = 145
; nozzle_volume_type = Standard
; only_one_wall_first_layer = 0
; ooze_prevention = 0
; other_layers_print_sequence = 0
; other_layers_print_sequence_nums = 0
; outer_wall_acceleration = 5000
; outer_wall_jerk = 9
; outer_wall_line_width = 0.42
; outer_wall_speed = 200
; overhang_1_4_speed = 0
; overhang_2_4_speed = 50
; overhang_3_4_speed = 30
; overhang_4_4_speed = 10
; overhang_fan_speed = 60
; overhang_fan_threshold = 25%
; overhang_threshold_participating_cooling = 95%
; overhang_totally_speed = 10
; override_filament_scarf_seam_setting = 0
; physical_extruder_map = 0
; post_process = 
; pre_start_fan_time = 0
; precise_outer_wall = 0
; precise_z_height = 0
; pressure_advance = 0.02
; prime_tower_brim_width = 3
; prime_tower_enable_framework = 0
; prime_tower_extra_rib_length = 0
; prime_tower_fillet_wall = 1
; prime_tower_flat_ironing = 1
; prime_tower_infill_gap = 150%
; prime_tower_lift_height = -1
; prime_tower_lift_speed = 90
; prime_tower_max_speed = 90
; prime_tower_rib_wall = 1
; prime_tower_rib_width = 8
; prime_tower_skip_points = 1
; prime_tower_width = 60
; prime_volume_mode = Default
; print_compatible_printers = "Bambu Lab H2S 0.4 nozzle"
; print_extruder_id = 1
; print_extruder_variant = "Direct Drive Standard"
; print_flow_ratio = 1
; print_sequence = by layer
; print_settings_id = 0.20mm Standard @BBL H2S
; printable_area = 0x0,340x0,340x320,0x320
; printable_height = 340
; printer_extruder_id = 1
; printer_extruder_variant = "Direct Drive Standard"
; printer_model = Bambu Lab H2S
; printer_notes = 
; printer_settings_id = Bambu Lab H2S 0.4 nozzle
; printer_structure = corexy
; printer_technology = FFF
; printer_variant = 0.4
; printing_by_object_gcode = 
; process_notes = 
; raft_contact_distance = 0.1
; raft_expansion = 1.5
; raft_first_layer_density = 90%
; raft_first_layer_expansion = -1
; raft_layers = 0
; reduce_crossing_wall = 0
; reduce_fan_stop_start_freq = 1
; reduce_infill_retraction = 1
; required_nozzle_HRC = 3
; resolution = 0.012
; retract_before_wipe = 0%
; retract_length_toolchange = 2
; retract_lift_above = 0
; retract_lift_below = 339
; retract_restart_extra = 0
; retract_restart_extra_toolchange = 0
; retract_when_changing_layer = 1
; retraction_distances_when_cut = 18
; retraction_distances_when_ec = 0
; retraction_length = 0.8
; retraction_minimum_travel = 1
; retraction_speed = 30
; role_base_wipe_speed = 1
; scan_first_layer = 0
; scarf_angle_threshold = 155
; seam_gap = 15%
; seam_placement_away_from_overhangs = 0
; seam_position = aligned
; seam_slope_conditional = 1
; seam_slope_entire_loop = 0
; seam_slope_gap = 0
; seam_slope_inner_walls = 1
; seam_slope_min_length = 10
; seam_slope_start_height = 10%
; seam_slope_steps = 10
; seam_slope_type = none
; silent_mode = 0
; single_extruder_multi_material = 1
; skeleton_infill_density = 15%
; skeleton_infill_line_width = 0.45
; skin_infill_density = 15%
; skin_infill_depth = 2
; skin_infill_line_width = 0.45
; skirt_distance = 2
; skirt_height = 1
; skirt_loops = 0
; slice_closing_radius = 0.049
; slicing_mode = regular
; slow_down_for_layer_cooling = 1
; slow_down_layer_time = 12
; slow_down_min_speed = 20
; slowdown_end_acc = 100000
; slowdown_end_height = 400
; slowdown_end_speed = 1000
; slowdown_start_acc = 100000
; slowdown_start_height = 0
; slowdown_start_speed = 1000
; small_perimeter_speed = 50%
; small_perimeter_threshold = 0
; smooth_coefficient = 4
; smooth_speed_discontinuity_area = 1
; solid_infill_filament = 0
; sparse_infill_acceleration = 100%
; sparse_infill_anchor = 400%
; sparse_infill_anchor_max = 20
; sparse_infill_density = 15%
; sparse_infill_filament = 0
; sparse_infill_line_width = 0.45
; sparse_infill_pattern = grid
; sparse_infill_speed = 350
; spiral_mode = 0
; spiral_mode_max_xy_smoothing = 200%
; spiral_mode_smooth = 0
; standby_temperature_delta = -5
; start_end_points = 30x-3,54x245
; supertack_plate_temp = 0
; supertack_plate_temp_initial_layer = 0
; support_air_filtration = 0
; support_angle = 0
; support_base_pattern = default
; support_base_pattern_spacing = 2.5
; support_bottom_interface_spacing = 0.5
; support_bottom_z_distance = 0.2
; support_chamber_temp_control = 1
; support_cooling_filter = 1
; support_critical_regions_only = 0
; support_expansion = 0
; support_filament = 0
; support_interface_bottom_layers = 2
; support_interface_filament = 0
; support_interface_loop_pattern = 0
; support_interface_not_for_body = 1
; support_interface_pattern = auto
; support_interface_spacing = 0.5
; support_interface_speed = 80
; support_interface_top_layers = 2
; support_line_width = 0.42
; support_object_first_layer_gap = 0.2
; support_object_skip_flush = 1
; support_object_xy_distance = 0.35
; support_on_build_plate_only = 0
; support_remove_small_overhang = 1
; support_speed = 150
; support_style = default
; support_threshold_angle = 30
; support_top_z_distance = 0.2
; support_type = tree(auto)
; symmetric_infill_y_axis = 0
; temperature_vitrification = 120
; template_custom_gcode = 
; textured_plate_temp = 110
; textured_plate_temp_initial_layer = 110
; thick_bridges = 0
; thumbnail_size = 50x50
; time_lapse_gcode = ;========Date 20250611========\n; SKIPPABLE_START\n; SKIPTYPE: timelapse\nM622.1 S1 ; for prev firware, default turned on\n\nM1002 judge_flag timelapse_record_flag\nM622 J1\n\nM400\n\n{if timelapse_type == 0} ; timelapse without wipe tower\n    M971 S11 C10 O0\n    M1004 S5 P1  ; external shutter\n{elsif timelapse_type == 1} ; timelapse with wipe tower\n\n    G150.3 ; move to garbage can\n    M400\n\n    M1004 S5 P1  ; external shutter\n    M400 P300\n\n    M971 S11 C10 O0\n    M400 P350\n\n    G90\n    G1 Z{max_layer_z + 3.0} F1200\n    G1 Y295 F30000\n    G1 Y265 F18000\n{endif}\nM623\n\n; SKIPPABLE_END\n
; timelapse_type = 0
; top_area_threshold = 200%
; top_color_penetration_layers = 5
; top_one_wall_type = all top
; top_shell_layers = 5
; top_shell_thickness = 1
; top_solid_infill_flow_ratio = 1
; top_surface_acceleration = 2000
; top_surface_jerk = 9
; top_surface_line_width = 0.42
; top_surface_pattern = monotonicline
; top_surface_speed = 200
; top_z_overrides_xy_distance = 0
; travel_acceleration = 10000
; travel_jerk = 9
; travel_speed = 1000
; travel_speed_z = 0
; tree_support_branch_angle = 45
; tree_support_branch_diameter = 2
; tree_support_branch_diameter_angle = 5
; tree_support_branch_distance = 5
; tree_support_wall_count = -1
; upward_compatible_machine = 
; use_firmware_retraction = 0
; use_relative_e_distances = 1
; vertical_shell_speed = 80%
; volumetric_speed_coefficients = "0 0 0 0 0 0"
; wall_distribution_count = 1
; wall_filament = 0
; wall_generator = classic
; wall_loops = 2
; wall_sequence = inner wall/outer wall
; wall_transition_angle = 10
; wall_transition_filter_deviation = 25%
; wall_transition_length = 100%
; wipe = 1
; wipe_distance = 2
; wipe_speed = 80%
; wipe_tower_no_sparse_layers = 0
; wipe_tower_rotation_angle = 0
; wipe_tower_x = 15
; wipe_tower_y = 220
; wrapping_detection_gcode = 
; wrapping_detection_layers = 20
; wrapping_exclude_area = 
; xy_contour_compensation = 0
; xy_hole_compensation = 0
; z_direction_outwall_speed_continuous = 0
; z_hop = 0.4
; z_hop_types = Auto Lift
; CONFIG_BLOCK_END

; EXECUTABLE_BLOCK_START
M73 P0 R39
M201 X20000 Y20000 Z500 E5000
M203 X1000 Y1000 Z30 E30
M204 P20000 R5000 T20000
M205 X9.00 Y9.00 Z3.00 E2.50
M106 S0
M106 P2 S0
; FEATURE: Custom
;===== machine: H2S =========================
;===== date: 2025/08/06 =====================

M993 A0 B0 C0 ; nozzle cam detection not allowed.

M400
;M73 P99

;=====printer start sound ===================
M17
M400 S1
M1006 S1
M1006 A53 B9 L99 C53 D9 M99 E53 F9 N99 
M1006 A56 B9 L99 C56 D9 M99 E56 F9 N99 
M1006 A61 B9 L99 C61 D9 M99 E61 F9 N99 
M1006 A53 B9 L99 C53 D9 M99 E53 F9 N99 
M1006 A56 B9 L99 C56 D9 M99 E56 F9 N99 
M1006 A61 B18 L99 C61 D18 M99 E61 F18 N99 
M1006 W
;=====printer start sound ===================

;===== reset machine status =================
M204 S10000
M630 S0 P0

G90
M17 D ; reset motor current to default
M960 S5 P1 ; turn on logo lamp
G90
M220 S100 ;Reset Feedrate
M221 S100 ;Reset Flowrate
M73.2   R1.0 ;Reset left time magnitude
G29.1 Z0 ; clear z-trim value first
M983.1 M1 
M901 D4
M481 S0 ; turn off cutter pos comp
;===== reset machine status =================

M620 M ;enable remap

;===== avoid end stop =================
G91
G380 S2 Z22 F1200
G380 S2 Z-12 F1200
G90
;===== avoid end stop =================

;==== set airduct mode ==== 



    M145 P1 ; set airduct mode to heating mode for heating
    M106 P2 S0 ; turn off auxiliary fan
    M106 P3 S0 ; turn off chamber fan


;==== set airduct mode ==== 

;===== start to heat heatbed & hotend==========

    M1002 set_filament_type:PC

    M104 S140
    M140 S110

    ;===== set chamber temperature ==========
    
        M145 P1 ; set airduct mode to heating mode
        M141 S60 ; Let Chamber begin to heat
    
    ;===== set chamber temperature ==========

;===== start to heat heatbead & hotend==========

;====== cog noise reduction=================
M982.2 S1 ; turn on cog noise reduction

;===== first homing start =====
M1002 gcode_claim_action : 13

G28 X T300

G150.3 F18000
T1000 O0 ;Preventing 3D Print Misalignment After Laser Operations

G150.1 F18000 ; wipe mouth to avoid filament stick to heatbed
G150.3 F18000
M400 P200
M972 S24 P0 T2000

M972 S26 P0 C0

M972 S35 P0 C0
M972 S41 P0 T5000; trash can anti-collision

G90
G1 X170 Y160 F30000

G28 Z P0 T250

;===== first homing end =====

M400
;M73 P99

;===== detection start =====

    
    M104 S190 ; rise temp in advance

    M972 S19 P0 C0 ; heatbed detection

    M972 S31 P0 T5000; Toolhead camera detection
    M972 S34 P0 T5000; Plate offset detection
;===== detection end =====

M400
;M73 P99

;===== prepare print temperature and material ==========
M400
M211 X0 Y0 Z0 ;turn off soft endstop
M975 S1 ; turn on input shaping

G29.2 S0 ; avoid invalid abl data

M620.10 A0 F498.898 H0.4 T290 P270 S1
M620.10 A1 F498.898 H0.4 T290 P270 S1

M620.11 P0 I0 E0

M620 S0A   ; switch material if AMS exist
M1002 gcode_claim_action : 4
M1002 set_filament_type:UNKNOWN
M400
T0
M400
M628 S0
M629
M400
M1002 set_filament_type:PC
M621 S0A

M104 S270
M400
M106 P1 S0

G29.2 S1
;===== prepare print temperature and material ==========

M400
;M73 P99

;===== auto extrude cali start =========================
M975 S1
M1002 judge_flag extrude_cali_flag

M622 J0
    M983.3 F8.33333 A0.4 ; cali dynamic extrusion compensation
M623

M622 J1
    M1002 set_filament_type:PC
    M1002 gcode_claim_action : 8

    M109 S280

    G90
    M83
    M983.3 F8.33333 A0.4 ; cali dynamic extrusion compensation

    M400
    M106 P1 S255
    M400 S5
    M106 P1 S0
    G150.3
M623

M622 J2
    M1002 set_filament_type:PC
    M1002 gcode_claim_action : 8

    M109 S280

    G90
    M83
    M983.3 F8.33333 A0.4 ; cali dynamic extrusion compensation

    M400
    M106 P1 S255
    M400 S5
    M106 P1 S0
    G150.3
M623

;===== auto extrude cali end =========================


    M106 P1 S0
    M400 S2
    M83
    G1 E45 F498.898
    G1 E-3 F1800
    M400 P500
    G150.2
    G150.1


G91
M73 P3 R38
G1 Y-16 F12000 ; move away from the trash bin
G90

M400
;M73 P99

;===== wipe right nozzle start =====

M1002 gcode_claim_action : 14
    G150 T270
    
        G150 T190
    
M106 S255 ; turn on fan to cool the nozzle

;===== wipe left nozzle end =====

M400
;M73 P99


    M1002 gcode_claim_action : 49
    M191 S60 ; wait for chamber temp


M400
;M73 P99

;===== bed leveling ==================================

M1002 judge_flag g29_before_print_flag

M190 S110; ensure bed temp
M109 S140
M106 S0 ; turn off fan , too noisy

G91
M73 P4 R37
G1 Z5 F1200
G90
G1 X275 Y300 F30000

M622 J1
    M1002 gcode_claim_action : 1
    G29.20 A3
    G29 A1 O X160 Y150 I20 J20
    M400
    M500 ; save cali data
M623
    
M622 J2
    M1002 gcode_claim_action : 1
    
        G29.20 A4
        G29 A2 O X160 Y150 I20 J20
    
    M400
    M500 ; save cali data
M623

M622 J0
    G28
M623

;===== bed leveling end ================================

M400
;M73 P99

M141 S60
M104 S270

;===== mech mode sweep start =====
    M1002 gcode_claim_action : 3

    G90
M73 P45 R21
    G1 Z5 F1200
    G1 X187 Y160 F20000
    T1000
    M400 P200

    M970.3 Q1 A5 K0 O1
    M974 Q1 S2 P0

    M970.3 Q0 A5 K0 O1
    M974 Q0 S2 P0

    M970.2 Q2 K0 W38 Z0.01
    M974 Q2 S2 P0
    M500

    M975 S1
;===== mech mode sweep end =====

M400
;M73 P99

G150.3 ; move to garbage can to wait for temp
M1026

M1002 gcode_claim_action : 0
M400
;M73 P99

;===== wait temperature reaching the reference value =======

M104 S270 ; rise to print tmpr

M140 S110 
M190 S110 

    ;========turn off light and fans =============
    M960 S1 P0 ; turn off laser
    M960 S2 P0 ; turn off laser
    M106 S0 ; turn off fan
    M106 P2 S0 ; turn off big fan

    ;============set motor current==================
    M400 S1

;===== wait temperature reaching the reference value =======

M400
;M73 P99

;===== for Textured PEI Plate , lower the nozzle as the nozzle was touching topmost of the texture when homing ==
    
        G29.1 Z-0.01 ; for Textured PEI Plate
    
    
G150.1

M975 S1 ; turn on mech mode supression
M983.4 S1 ; turn on deformation compensation 
G29.2 S1 ; turn on pos comp
G29.7 S1

G90
G1 Z5 F1200
G1 Y295 F30000
G1 Y265 F18000

;===== nozzle load line ===============================
    G29.2 S1 ; ensure z comp turn on
    G90
    M83
    G1 Z5 F1200
    G1 X270 Y-0.5 F60000
    G28.14
    G29.2 S0
    G91
    G1 Z0.8 F1200
    G90
    G1 X250 F60000
    M109 S270
    M83
    G1 E5 F249.449
M73 P46 R21
    G1 X290 E20 F249.449
    G91
    G3 Z0.4 I1.217 J0 P1 F60000
    G90
    M83
    G29.2 S1 ; ensure z comp turn on
;===== noozle load line end ===========================

M400
;M73 P99

M993 A1 B1 C1 ; nozzle cam detection allowed.



M1015.4 S0 K0 H0.4 ;disable E air printing detect


M620.6 I0 W1 ;enable ams air printing detect

M211 Z1
G29.99


M1015.3 S0;disable tpu clog detect

; MACHINE_START_GCODE_END
; filament start gcode
;VT0
G90
G21
M83 ; use relative distances for extrusion
M981 S1 P20000 ;open spaghetti detector
; CHANGE_LAYER
; Z_HEIGHT: 0.2
; LAYER_HEIGHT: 0.2
G1 E-.4 F1800
; layer num/total_layer_count: 1/100
; update layer progress
M73 L1
M991 S0 P0 ;notify layer change
M106 S0
M106 P2 S0
M204 S6000
G1 Z.4 F60000
;========Date 20250611========
; SKIPPABLE_START
; SKIPTYPE: timelapse
M622.1 S1 ; for prev firware, default turned on

M1002 judge_flag timelapse_record_flag
M622 J1

M400

 ; timelapse without wipe tower
    M971 S11 C10 O0
    M1004 S5 P1  ; external shutter

M623

; SKIPPABLE_END

; OBJECT_ID: 15
G1 X179.143 Y169.143
G1 Z.2
G1 E.4 F1800
; FEATURE: Inner wall
; LINE_WIDTH: 0.5
G1 F3000
M204 S500
G1 X160.857 Y169.143 E.65328
G1 X160.857 Y150.857 E.65328
G1 X179.143 Y150.857 E.65328
G1 X179.143 Y169.083 E.65114
M204 S6000
G1 X179.6 Y169.6 F60000
; FEATURE: Outer wall
G1 F3000
M204 S500
G1 X160.4 Y169.6 E.68594
G1 X160.4 Y150.4 E.68594
G1 X179.6 Y150.4 E.68594
G1 X179.6 Y169.54 E.6838
; WIPE_START
G1 X178.6 Y169.543 E-.38
; WIPE_END
G1 E-.02 F1800
M204 S6000
G17
G3 Z.6 I1.216 J-.038 P1  F60000
G1 X178.026 Y151.04 Z.6
G1 Z.2
G1 E.4 F1800
; FEATURE: Bottom surface
; LINE_WIDTH: 0.50487
G1 F4849
M204 S500
G1 X178.754 Y151.769 E.03721
G1 X178.754 Y152.422 E.02359
G1 X177.578 Y151.246 E.06006
G1 X176.925 Y151.246 E.02359
G1 X178.754 Y153.075 E.09342
G1 X178.754 Y153.728 E.02359
G1 X176.272 Y151.246 E.12678
G1 X175.618 Y151.246 E.02359
G1 X178.754 Y154.382 E.16014
G1 X178.754 Y155.035 E.02359
G1 X174.965 Y151.246 E.1935
G1 X174.312 Y151.246 E.02359
G1 X178.754 Y155.688 E.22686
G1 X178.754 Y156.342 E.02359
G1 X173.658 Y151.246 E.26021
G1 X173.005 Y151.246 E.02359
G1 X178.754 Y156.995 E.29357
G1 X178.754 Y157.648 E.02359
G1 X172.352 Y151.246 E.32693
G1 X171.699 Y151.246 E.02359
G1 X178.754 Y158.301 E.36029
G1 X178.754 Y158.955 E.02359
G1 X171.045 Y151.246 E.39365
G1 X170.392 Y151.246 E.02359
G1 X178.754 Y159.608 E.42701
G1 X178.754 Y160.261 E.02359
G1 X169.739 Y151.246 E.46037
G1 X169.085 Y151.246 E.02359
G1 X178.754 Y160.915 E.49373
G1 X178.754 Y161.568 E.02359
G1 X168.432 Y151.246 E.52709
G1 X167.779 Y151.246 E.02359
G1 X178.754 Y162.221 E.56044
G1 X178.754 Y162.875 E.02359
G1 X167.125 Y151.246 E.5938
G1 X166.472 Y151.246 E.02359
G1 X178.754 Y163.528 E.62716
G1 X178.754 Y164.181 E.02359
G1 X165.819 Y151.246 E.66052
G1 X165.166 Y151.246 E.02359
M73 P46 R20
G1 X178.754 Y164.834 E.69388
G1 X178.754 Y165.488 E.02359
G1 X164.512 Y151.246 E.72724
G1 X163.859 Y151.246 E.02359
G1 X178.754 Y166.141 E.7606
G1 X178.754 Y166.794 E.02359
G1 X163.206 Y151.246 E.79396
G1 X162.552 Y151.246 E.02359
G1 X178.754 Y167.448 E.82732
G1 X178.754 Y168.101 E.02359
G1 X161.899 Y151.246 E.86068
G1 X161.246 Y151.246 E.02359
G1 X178.754 Y168.754 E.89403
G1 X178.101 Y168.754 E.02358
M73 P47 R20
G1 X161.246 Y151.899 E.8607
G1 X161.246 Y152.552 E.02359
G1 X177.448 Y168.754 E.82734
G1 X176.795 Y168.754 E.02359
G1 X161.246 Y153.205 E.79398
G1 X161.246 Y153.859 E.02359
G1 X176.141 Y168.754 E.76062
G1 X175.488 Y168.754 E.02359
G1 X161.246 Y154.512 E.72726
G1 X161.246 Y155.165 E.02359
G1 X174.835 Y168.754 E.6939
G1 X174.182 Y168.754 E.02359
G1 X161.246 Y155.818 E.66054
G1 X161.246 Y156.472 E.02359
G1 X173.528 Y168.754 E.62718
G1 X172.875 Y168.754 E.02359
G1 X161.246 Y157.125 E.59383
G1 X161.246 Y157.778 E.02359
G1 X172.222 Y168.754 E.56047
G1 X171.568 Y168.754 E.02359
G1 X161.246 Y158.432 E.52711
G1 X161.246 Y159.085 E.02359
G1 X170.915 Y168.754 E.49375
G1 X170.262 Y168.754 E.02359
G1 X161.246 Y159.738 E.46039
G1 X161.246 Y160.392 E.02359
G1 X169.609 Y168.754 E.42703
G1 X168.955 Y168.754 E.02359
G1 X161.246 Y161.045 E.39367
G1 X161.246 Y161.698 E.02359
G1 X168.302 Y168.754 E.36031
G1 X167.649 Y168.754 E.02359
G1 X161.246 Y162.351 E.32695
G1 X161.246 Y163.005 E.02359
G1 X166.995 Y168.754 E.2936
G1 X166.342 Y168.754 E.02359
G1 X161.246 Y163.658 E.26024
G1 X161.246 Y164.311 E.02359
G1 X165.689 Y168.754 E.22688
G1 X165.035 Y168.754 E.02359
G1 X161.246 Y164.965 E.19352
G1 X161.246 Y165.618 E.02359
G1 X164.382 Y168.754 E.16016
G1 X163.729 Y168.754 E.02359
G1 X161.246 Y166.271 E.1268
G1 X161.246 Y166.924 E.02359
G1 X163.076 Y168.754 E.09344
G1 X162.422 Y168.754 E.02359
G1 X161.246 Y167.578 E.06008
G1 X161.246 Y168.231 E.02359
G1 X161.975 Y168.96 E.03723
; CHANGE_LAYER
; Z_HEIGHT: 0.4
; LAYER_HEIGHT: 0.2
; WIPE_START
G1 F6300
G1 X161.268 Y168.253 E-.38
; WIPE_END
G1 E-.02 F1800
; layer num/total_layer_count: 2/100
; update layer progress
M73 L2
M991 S0 P1 ;notify layer change
; open powerlost recovery
M1003 S1
M104 S280 ; set nozzle temperature
M204 S10000
G17
G3 Z.6 I1.217 J0 P1  F60000
;========Date 20250611========
; SKIPPABLE_START
; SKIPTYPE: timelapse
M622.1 S1 ; for prev firware, default turned on

M1002 judge_flag timelapse_record_flag
M622 J1

M400

 ; timelapse without wipe tower
    M971 S11 C10 O0
    M1004 S5 P1  ; external shutter

M623

; SKIPPABLE_END

; OBJECT_ID: 15
G1 X179.398 Y169.398
G1 Z.4
G1 E.4 F1800
; FEATURE: Inner wall
; LINE_WIDTH: 0.45
G1 F5317
G1 X160.602 Y169.398 E.59805
G1 X160.602 Y150.602 E.59805
G1 X179.398 Y150.602 E.59805
G1 X179.398 Y169.338 E.59614
G1 X179.79 Y169.79 F60000
; FEATURE: Outer wall
; LINE_WIDTH: 0.42
G1 F5317
M204 S5000
G1 X160.21 Y169.79 E.57708
G1 X160.21 Y150.21 E.57708
G1 X179.79 Y150.21 E.57708
G1 X179.79 Y169.73 E.57531
; WIPE_START
G1 F12000
M204 S10000
G1 X178.79 Y169.733 E-.38
; WIPE_END
G1 E-.02 F1800
G17
G3 Z.8 I1.022 J-.661 P1  F60000
G1 X178.467 Y169.234 Z.8
G1 Z.4
G1 E.4 F1800
; FEATURE: Internal solid infill
; LINE_WIDTH: 0.42222
G1 F5317
G1 X179.065 Y168.637 E.02504
G1 X179.065 Y168.101 E.0159
G1 X178.101 Y169.065 E.04042
G1 X177.564 Y169.065 E.0159
G1 X179.065 Y167.564 E.06291
G1 X179.065 Y167.028 E.0159
G1 X177.028 Y169.065 E.0854
G1 X176.491 Y169.065 E.0159
G1 X179.065 Y166.491 E.10789
G1 X179.065 Y165.955 E.0159
G1 X175.955 Y169.065 E.13038
G1 X175.419 Y169.065 E.0159
G1 X179.065 Y165.419 E.15287
G1 X179.065 Y164.882 E.0159
G1 X174.882 Y169.065 E.17536
G1 X174.346 Y169.065 E.0159
G1 X179.065 Y164.346 E.19785
G1 X179.065 Y163.809 E.0159
G1 X173.809 Y169.065 E.22034
G1 X173.273 Y169.065 E.0159
G1 X179.065 Y163.273 E.24283
G1 X179.065 Y162.737 E.0159
G1 X172.737 Y169.065 E.26532
G1 X172.2 Y169.065 E.0159
G1 X179.065 Y162.2 E.28781
G1 X179.065 Y161.664 E.0159
G1 X171.664 Y169.065 E.3103
G1 X171.127 Y169.065 E.0159
G1 X179.065 Y161.127 E.33279
G1 X179.065 Y160.591 E.0159
G1 X170.591 Y169.065 E.35528
G1 X170.054 Y169.065 E.0159
G1 X179.065 Y160.054 E.37777
G1 X179.065 Y159.518 E.0159
G1 X169.518 Y169.065 E.40026
G1 X168.982 Y169.065 E.0159
G1 X179.065 Y158.982 E.42275
G1 X179.065 Y158.445 E.0159
G1 X168.445 Y169.065 E.44524
G1 X167.909 Y169.065 E.0159
G1 X179.065 Y157.909 E.46773
G1 X179.065 Y157.372 E.0159
G1 X167.372 Y169.065 E.49022
G1 X166.836 Y169.065 E.0159
G1 X179.065 Y156.836 E.51271
G1 X179.065 Y156.3 E.0159
G1 X166.3 Y169.065 E.5352
G1 X165.763 Y169.065 E.0159
G1 X179.065 Y155.763 E.55769
G1 X179.065 Y155.227 E.0159
G1 X165.227 Y169.065 E.58018
G1 X164.69 Y169.065 E.0159
G1 X179.065 Y154.69 E.60267
G1 X179.065 Y154.154 E.0159
G1 X164.154 Y169.065 E.62516
G1 X163.618 Y169.065 E.0159
G1 X179.065 Y153.618 E.64765
G1 X179.065 Y153.081 E.0159
G1 X163.081 Y169.065 E.67014
G1 X162.545 Y169.065 E.0159
G1 X179.065 Y152.545 E.69263
G1 X179.065 Y152.008 E.0159
G1 X162.008 Y169.065 E.71512
G1 X161.472 Y169.065 E.0159
G1 X179.065 Y151.472 E.73761
G1 X179.065 Y150.935 E.0159
G1 X160.935 Y169.065 E.7601
G1 X160.935 Y168.528 E.0159
G1 X178.528 Y150.935 E.73762
G1 X177.992 Y150.935 E.0159
G1 X160.935 Y167.992 E.71513
G1 X160.935 Y167.456 E.0159
G1 X177.456 Y150.935 E.69264
G1 X176.919 Y150.935 E.0159
G1 X160.935 Y166.919 E.67015
G1 X160.935 Y166.383 E.0159
G1 X176.383 Y150.935 E.64766
G1 X175.846 Y150.935 E.0159
G1 X160.935 Y165.846 E.62517
G1 X160.935 Y165.31 E.0159
G1 X175.31 Y150.935 E.60268
G1 X174.774 Y150.935 E.0159
G1 X160.935 Y164.774 E.58019
G1 X160.935 Y164.237 E.0159
G1 X174.237 Y150.935 E.5577
G1 X173.701 Y150.935 E.0159
G1 X160.935 Y163.701 E.53521
G1 X160.935 Y163.164 E.0159
G1 X173.164 Y150.935 E.51272
G1 X172.628 Y150.935 E.0159
G1 X160.935 Y162.628 E.49023
G1 X160.935 Y162.091 E.0159
G1 X172.092 Y150.935 E.46774
G1 X171.555 Y150.935 E.0159
G1 X160.935 Y161.555 E.44525
G1 X160.935 Y161.019 E.0159
G1 X171.019 Y150.935 E.42276
G1 X170.482 Y150.935 E.0159
G1 X160.935 Y160.482 E.40027
G1 X160.935 Y159.946 E.0159
G1 X169.946 Y150.935 E.37778
G1 X169.409 Y150.935 E.0159
G1 X160.935 Y159.409 E.35529
G1 X160.935 Y158.873 E.0159
G1 X168.873 Y150.935 E.3328
G1 X168.337 Y150.935 E.0159
G1 X160.935 Y158.337 E.31031
G1 X160.935 Y157.8 E.0159
G1 X167.8 Y150.935 E.28782
G1 X167.264 Y150.935 E.0159
G1 X160.935 Y157.264 E.26533
G1 X160.935 Y156.727 E.0159
G1 X166.727 Y150.935 E.24284
G1 X166.191 Y150.935 E.0159
G1 X160.935 Y156.191 E.22035
G1 X160.935 Y155.655 E.0159
G1 X165.655 Y150.935 E.19786
G1 X165.118 Y150.935 E.0159
G1 X160.935 Y155.118 E.17537
G1 X160.935 Y154.582 E.0159
G1 X164.582 Y150.935 E.15288
G1 X164.045 Y150.935 E.0159
G1 X160.935 Y154.045 E.13039
G1 X160.935 Y153.509 E.0159
G1 X163.509 Y150.935 E.1079
G1 X162.973 Y150.935 E.0159
G1 X160.935 Y152.973 E.08541
G1 X160.935 Y152.436 E.0159
G1 X162.436 Y150.935 E.06292
G1 X161.9 Y150.935 E.0159
G1 X160.935 Y151.9 E.04043
G1 X160.935 Y151.363 E.0159
G1 X161.533 Y150.766 E.02506
; CHANGE_LAYER
; Z_HEIGHT: 0.6
; LAYER_HEIGHT: 0.2
; WIPE_START
G1 F15000
G1 X160.935 Y151.363 E-.32117
G1 X160.935 Y151.518 E-.05884
; WIPE_END
G1 E-.02 F1800
; layer num/total_layer_count: 3/100
; update layer progress
M73 L3
M991 S0 P2 ;notify layer change
G17
G3 Z.8 I1.217 J0 P1  F60000
;========Date 20250611========
; SKIPPABLE_START
; SKIPTYPE: timelapse
M622.1 S1 ; for prev firware, default turned on

M1002 judge_flag timelapse_record_flag
M622 J1

M400

 ; timelapse without wipe tower
    M971 S11 C10 O0
    M1004 S5 P1  ; external shutter

M623

; SKIPPABLE_END

; OBJECT_ID: 15
G1 X179.398 Y169.398
G1 Z.6
G1 E.4 F1800
; FEATURE: Inner wall
; LINE_WIDTH: 0.45
G1 F5326
G1 X160.602 Y169.398 E.59805
G1 X160.602 Y150.602 E.59805
G1 X179.398 Y150.602 E.59805
G1 X179.398 Y169.338 E.59614
G1 X179.79 Y169.79 F60000
; FEATURE: Outer wall
; LINE_WIDTH: 0.42
G1 F5326
M204 S5000
G1 X160.21 Y169.79 E.57708
G1 X160.21 Y150.21 E.57708
G1 X179.79 Y150.21 E.57708
G1 X179.79 Y169.73 E.57531
; WIPE_START
G1 F12000
M204 S10000
M73 P48 R20
G1 X178.79 Y169.733 E-.38
; WIPE_END
G1 E-.02 F1800
G17
G3 Z1 I1.217 J.03 P1  F60000
G1 X179.234 Y151.533 Z1
G1 Z.6
G1 E.4 F1800
; FEATURE: Internal solid infill
; LINE_WIDTH: 0.42222
G1 F5326
G1 X178.637 Y150.935 E.02504
G1 X178.101 Y150.935 E.0159
G1 X179.065 Y151.899 E.04042
G1 X179.065 Y152.436 E.0159
G1 X177.564 Y150.935 E.06291
G1 X177.028 Y150.935 E.0159
G1 X179.065 Y152.972 E.0854
G1 X179.065 Y153.509 E.0159
G1 X176.491 Y150.935 E.10789
G1 X175.955 Y150.935 E.0159
G1 X179.065 Y154.045 E.13038
G1 X179.065 Y154.581 E.0159
G1 X175.419 Y150.935 E.15287
G1 X174.882 Y150.935 E.0159
G1 X179.065 Y155.118 E.17536
G1 X179.065 Y155.654 E.0159
G1 X174.346 Y150.935 E.19785
G1 X173.809 Y150.935 E.0159
G1 X179.065 Y156.191 E.22034
G1 X179.065 Y156.727 E.0159
G1 X173.273 Y150.935 E.24283
G1 X172.737 Y150.935 E.0159
G1 X179.065 Y157.263 E.26532
G1 X179.065 Y157.8 E.0159
G1 X172.2 Y150.935 E.28781
G1 X171.664 Y150.935 E.0159
G1 X179.065 Y158.336 E.3103
G1 X179.065 Y158.873 E.0159
G1 X171.127 Y150.935 E.33279
G1 X170.591 Y150.935 E.0159
G1 X179.065 Y159.409 E.35528
G1 X179.065 Y159.946 E.0159
G1 X170.054 Y150.935 E.37777
G1 X169.518 Y150.935 E.0159
G1 X179.065 Y160.482 E.40026
G1 X179.065 Y161.018 E.0159
G1 X168.982 Y150.935 E.42275
G1 X168.445 Y150.935 E.0159
G1 X179.065 Y161.555 E.44524
G1 X179.065 Y162.091 E.0159
G1 X167.909 Y150.935 E.46773
G1 X167.372 Y150.935 E.0159
G1 X179.065 Y162.628 E.49022
G1 X179.065 Y163.164 E.0159
G1 X166.836 Y150.935 E.51271
G1 X166.3 Y150.935 E.0159
G1 X179.065 Y163.7 E.5352
G1 X179.065 Y164.237 E.0159
G1 X165.763 Y150.935 E.55769
G1 X165.227 Y150.935 E.0159
G1 X179.065 Y164.773 E.58018
G1 X179.065 Y165.31 E.0159
G1 X164.69 Y150.935 E.60267
G1 X164.154 Y150.935 E.0159
G1 X179.065 Y165.846 E.62516
G1 X179.065 Y166.382 E.0159
G1 X163.618 Y150.935 E.64765
G1 X163.081 Y150.935 E.0159
G1 X179.065 Y166.919 E.67014
G1 X179.065 Y167.455 E.0159
G1 X162.545 Y150.935 E.69263
G1 X162.008 Y150.935 E.0159
G1 X179.065 Y167.992 E.71512
G1 X179.065 Y168.528 E.0159
G1 X161.472 Y150.935 E.73761
G1 X160.936 Y150.935 E.0159
G1 X179.065 Y169.065 E.7601
G1 X178.528 Y169.065 E.0159
G1 X160.935 Y151.472 E.73762
G1 X160.935 Y152.008 E.0159
G1 X177.992 Y169.065 E.71513
G1 X177.456 Y169.065 E.0159
G1 X160.935 Y152.544 E.69264
G1 X160.935 Y153.081 E.0159
G1 X176.919 Y169.065 E.67015
G1 X176.383 Y169.065 E.0159
G1 X160.935 Y153.617 E.64766
G1 X160.935 Y154.154 E.0159
G1 X175.846 Y169.065 E.62517
G1 X175.31 Y169.065 E.0159
G1 X160.935 Y154.69 E.60268
G1 X160.935 Y155.226 E.0159
G1 X174.774 Y169.065 E.58019
G1 X174.237 Y169.065 E.0159
G1 X160.935 Y155.763 E.5577
G1 X160.935 Y156.299 E.0159
G1 X173.701 Y169.065 E.53521
G1 X173.164 Y169.065 E.0159
G1 X160.935 Y156.836 E.51272
G1 X160.935 Y157.372 E.0159
G1 X172.628 Y169.065 E.49023
G1 X172.092 Y169.065 E.0159
G1 X160.935 Y157.908 E.46774
G1 X160.935 Y158.445 E.0159
G1 X171.555 Y169.065 E.44525
G1 X171.019 Y169.065 E.0159
G1 X160.935 Y158.981 E.42276
G1 X160.935 Y159.518 E.0159
G1 X170.482 Y169.065 E.40027
G1 X169.946 Y169.065 E.0159
G1 X160.935 Y160.054 E.37778
G1 X160.935 Y160.591 E.0159
G1 X169.409 Y169.065 E.35529
G1 X168.873 Y169.065 E.0159
G1 X160.935 Y161.127 E.3328
G1 X160.935 Y161.663 E.0159
G1 X168.337 Y169.065 E.31031
G1 X167.8 Y169.065 E.0159
G1 X160.935 Y162.2 E.28782
G1 X160.935 Y162.736 E.0159
G1 X167.264 Y169.065 E.26533
G1 X166.727 Y169.065 E.0159
G1 X160.935 Y163.273 E.24284
G1 X160.935 Y163.809 E.0159
G1 X166.191 Y169.065 E.22035
G1 X165.655 Y169.065 E.0159
G1 X160.935 Y164.345 E.19786
G1 X160.935 Y164.882 E.0159
G1 X165.118 Y169.065 E.17537
G1 X164.582 Y169.065 E.0159
G1 X160.935 Y165.418 E.15288
G1 X160.935 Y165.955 E.0159
G1 X164.045 Y169.065 E.13039
G1 X163.509 Y169.065 E.0159
G1 X160.935 Y166.491 E.1079
G1 X160.935 Y167.027 E.0159
G1 X162.973 Y169.065 E.08541
G1 X162.436 Y169.065 E.0159
G1 X160.935 Y167.564 E.06292
G1 X160.935 Y168.1 E.0159
G1 X161.9 Y169.065 E.04043
G1 X161.363 Y169.065 E.0159
G1 X160.766 Y168.467 E.02506
; CHANGE_LAYER
; Z_HEIGHT: 0.8
; LAYER_HEIGHT: 0.2
; WIPE_START
G1 F15000
G1 X161.363 Y169.065 E-.32117
G1 X161.518 Y169.065 E-.05883
; WIPE_END
G1 E-.02 F1800
; layer num/total_layer_count: 4/100
; update layer progress
M73 L4
M991 S0 P3 ;notify layer change
M106 S99.45
G17
G3 Z1 I1.217 J0 P1  F60000
;========Date 20250611========
; SKIPPABLE_START
; SKIPTYPE: timelapse
M622.1 S1 ; for prev firware, default turned on

M1002 judge_flag timelapse_record_flag
M622 J1

M400

 ; timelapse without wipe tower
    M971 S11 C10 O0
    M1004 S5 P1  ; external shutter

M623

; SKIPPABLE_END

; OBJECT_ID: 15
G1 X179.398 Y169.398
G1 Z.8
G1 E.4 F1800
; FEATURE: Inner wall
; LINE_WIDTH: 0.45
G1 F1574
G1 X160.602 Y169.398 E.59805
G1 X160.602 Y150.602 E.59805
G1 X179.398 Y150.602 E.59805
G1 X179.398 Y169.338 E.59614
G1 X179.79 Y169.79 F60000
; FEATURE: Outer wall
; LINE_WIDTH: 0.42
G1 F1574
M204 S5000
G1 X160.21 Y169.79 E.57708
G1 X160.21 Y150.21 E.57708
G1 X179.79 Y150.21 E.57708
G1 X179.79 Y169.73 E.57531
; WIPE_START
G1 F12000
M204 S10000
G1 X178.79 Y169.733 E-.38
; WIPE_END
G1 E-.02 F1800
G17
G3 Z1.2 I1.217 J.022 P1  F60000
G1 X179.05 Y155.326 Z1.2
G1 Z.8
G1 E.4 F1800
; FEATURE: Sparse infill
; LINE_WIDTH: 0.45
G1 F1574
G1 X179.05 Y153.698 E.05181
G1 X176.302 Y150.95 E.12363
G1 X179.05 Y150.95 E.08742
G1 X160.95 Y169.05 E.81442
G1 X160.95 Y166.302 E.08742
G1 X163.698 Y169.05 E.12363
G1 X168.626 Y169.05 E.15681
G1 X179.05 Y158.626 E.46903
G1 X179.05 Y161.374 E.08742
G1 X168.626 Y150.95 E.46902
G1 X171.374 Y150.95 E.08742
G1 X160.95 Y161.374 E.46902
G1 X160.95 Y158.626 E.08742
G1 X171.374 Y169.05 E.46902
G1 X176.302 Y169.05 E.15681
G1 X179.05 Y166.302 E.12363
G1 X179.05 Y169.05 E.08742
G1 X160.95 Y150.95 E.81442
G1 X163.698 Y150.95 E.08742
G1 X160.95 Y153.698 E.12363
G1 X160.95 Y155.326 E.05181
; CHANGE_LAYER
; Z_HEIGHT: 1
; LAYER_HEIGHT: 0.2
; WIPE_START
M73 P49 R20
G1 F14739.13
G1 X160.95 Y154.326 E-.38
; WIPE_END
G1 E-.02 F1800
; layer num/total_layer_count: 5/100
; update layer progress
M73 L5
M991 S0 P4 ;notify layer change
G17
G3 Z1.2 I1.217 J0 P1  F60000
;========Date 20250611========
; SKIPPABLE_START
; SKIPTYPE: timelapse
M622.1 S1 ; for prev firware, default turned on

M1002 judge_flag timelapse_record_flag
M622 J1

M400

 ; timelapse without wipe tower
    M971 S11 C10 O0
    M1004 S5 P1  ; external shutter

M623

; SKIPPABLE_END

; OBJECT_ID: 15
G1 X179.398 Y169.398
G1 Z1
G1 E.4 F1800
; FEATURE: Inner wall
G1 F1576
G1 X160.602 Y169.398 E.59805
G1 X160.602 Y150.602 E.59805
G1 X179.398 Y150.602 E.59805
G1 X179.398 Y169.338 E.59614
G1 X179.79 Y169.79 F60000
; FEATURE: Outer wall
; LINE_WIDTH: 0.42
G1 F1576
M204 S5000
G1 X160.21 Y169.79 E.57708
G1 X160.21 Y150.21 E.57708
G1 X179.79 Y150.21 E.57708
G1 X179.79 Y169.73 E.57531
; WIPE_START
G1 F12000
M204 S10000
G1 X178.79 Y169.733 E-.38
; WIPE_END
G1 E-.02 F1800
G17
G3 Z1.4 I.765 J-.947 P1  F60000
G1 X160.95 Y155.326 Z1.4
G1 Z1
G1 E.4 F1800
; FEATURE: Sparse infill
; LINE_WIDTH: 0.45
G1 F1576
G1 X160.95 Y153.698 E.05181
G1 X163.698 Y150.95 E.12363
G1 X160.95 Y150.95 E.08742
G1 X179.05 Y169.05 E.81442
G1 X179.05 Y166.302 E.08742
G1 X176.302 Y169.05 E.12363
G1 X171.374 Y169.05 E.15681
G1 X160.95 Y158.626 E.46902
G1 X160.95 Y161.374 E.08742
G1 X171.374 Y150.95 E.46902
G1 X168.626 Y150.95 E.08742
G1 X179.05 Y161.374 E.46902
G1 X179.05 Y158.626 E.08742
M73 P49 R19
G1 X168.626 Y169.05 E.46903
G1 X163.698 Y169.05 E.15681
G1 X160.95 Y166.302 E.12363
G1 X160.95 Y169.05 E.08742
G1 X179.05 Y150.95 E.81442
G1 X176.302 Y150.95 E.08742
G1 X179.05 Y153.698 E.12363
G1 X179.05 Y155.326 E.05181
; CHANGE_LAYER
; Z_HEIGHT: 1.2
; LAYER_HEIGHT: 0.2
; WIPE_START
G1 F14739.13
G1 X179.05 Y154.326 E-.38
; WIPE_END
G1 E-.02 F1800
; layer num/total_layer_count: 6/100
; update layer progress
M73 L6
M991 S0 P5 ;notify layer change
G17
G3 Z1.4 I1.217 J0 P1  F60000
;========Date 20250611========
; SKIPPABLE_START
; SKIPTYPE: timelapse
M622.1 S1 ; for prev firware, default turned on

M1002 judge_flag timelapse_record_flag
M622 J1

M400

 ; timelapse without wipe tower
    M971 S11 C10 O0
    M1004 S5 P1  ; external shutter

M623

; SKIPPABLE_END

; OBJECT_ID: 15
G1 X179.398 Y169.398
G1 Z1.2
G1 E.4 F1800
; FEATURE: Inner wall
G1 F1574
G1 X160.602 Y169.398 E.59805
G1 X160.602 Y150.602 E.59805
G1 X179.398 Y150.602 E.59805
G1 X179.398 Y169.338 E.59614
G1 X179.79 Y169.79 F60000
; FEATURE: Outer wall
; LINE_WIDTH: 0.42
G1 F1574
M204 S5000
G1 X160.21 Y169.79 E.57708
G1 X160.21 Y150.21 E.57708
G1 X179.79 Y150.21 E.57708
G1 X179.79 Y169.73 E.57531
; WIPE_START
G1 F12000
M204 S10000
G1 X178.79 Y169.733 E-.38
; WIPE_END
G1 E-.02 F1800
G17
G3 Z1.6 I1.217 J.022 P1  F60000
G1 X179.05 Y155.326 Z1.6
G1 Z1.2
G1 E.4 F1800
; FEATURE: Sparse infill
; LINE_WIDTH: 0.45
G1 F1574
G1 X179.05 Y153.698 E.05181
G1 X176.302 Y150.95 E.12363
G1 X179.05 Y150.95 E.08742
G1 X160.95 Y169.05 E.81442
G1 X160.95 Y166.302 E.08742
G1 X163.698 Y169.05 E.12363
G1 X168.626 Y169.05 E.15681
G1 X179.05 Y158.626 E.46903
G1 X179.05 Y161.374 E.08742
G1 X168.626 Y150.95 E.46902
G1 X171.374 Y150.95 E.08742
G1 X160.95 Y161.374 E.46902
G1 X160.95 Y158.626 E.08742
G1 X171.374 Y169.05 E.46902
G1 X176.302 Y169.05 E.15681
G1 X179.05 Y166.302 E.12363
G1 X179.05 Y169.05 E.08742
G1 X160.95 Y150.95 E.81442
G1 X163.698 Y150.95 E.08742
M73 P50 R19
G1 X160.95 Y153.698 E.12363
G1 X160.95 Y155.326 E.05181
; CHANGE_LAYER
; Z_HEIGHT: 1.4
; LAYER_HEIGHT: 0.2
; WIPE_START
G1 F14739.13
G1 X160.95 Y154.326 E-.38
; WIPE_END
G1 E-.02 F1800
; layer num/total_layer_count: 7/100
; update layer progress
M73 L7
M991 S0 P6 ;notify layer change
G17
G3 Z1.6 I1.217 J0 P1  F60000
;========Date 20250611========
; SKIPPABLE_START
; SKIPTYPE: timelapse
M622.1 S1 ; for prev firware, default turned on

M1002 judge_flag timelapse_record_flag
M622 J1

M400

 ; timelapse without wipe tower
    M971 S11 C10 O0
    M1004 S5 P1  ; external shutter

M623

; SKIPPABLE_END

; OBJECT_ID: 15
G1 X179.398 Y169.398
G1 Z1.4
G1 E.4 F1800
; FEATURE: Inner wall
G1 F1576
G1 X160.602 Y169.398 E.59805
G1 X160.602 Y150.602 E.59805
G1 X179.398 Y150.602 E.59805
G1 X179.398 Y169.338 E.59614
G1 X179.79 Y169.79 F60000
; FEATURE: Outer wall
; LINE_WIDTH: 0.42
G1 F1576
M204 S5000
G1 X160.21 Y169.79 E.57708
G1 X160.21 Y150.21 E.57708
G1 X179.79 Y150.21 E.57708
G1 X179.79 Y169.73 E.57531
; WIPE_START
G1 F12000
M204 S10000
G1 X178.79 Y169.733 E-.38
; WIPE_END
G1 E-.02 F1800
G17
G3 Z1.8 I.765 J-.947 P1  F60000
G1 X160.95 Y155.326 Z1.8
G1 Z1.4
G1 E.4 F1800
; FEATURE: Sparse infill
; LINE_WIDTH: 0.45
G1 F1576
G1 X160.95 Y153.698 E.05181
G1 X163.698 Y150.95 E.12363
G1 X160.95 Y150.95 E.08742
G1 X179.05 Y169.05 E.81442
G1 X179.05 Y166.302 E.08742
G1 X176.302 Y169.05 E.12363
G1 X171.374 Y169.05 E.15681
G1 X160.95 Y158.626 E.46902
G1 X160.95 Y161.374 E.08742
G1 X171.374 Y150.95 E.46902
G1 X168.626 Y150.95 E.08742
G1 X179.05 Y161.374 E.46902
G1 X179.05 Y158.626 E.08742
G1 X168.626 Y169.05 E.46903
G1 X163.698 Y169.05 E.15681
G1 X160.95 Y166.302 E.12363
G1 X160.95 Y169.05 E.08742
G1 X179.05 Y150.95 E.81442
G1 X176.302 Y150.95 E.08742
G1 X179.05 Y153.698 E.12363
G1 X179.05 Y155.326 E.05181
; CHANGE_LAYER
; Z_HEIGHT: 1.6
; LAYER_HEIGHT: 0.2
; WIPE_START
G1 F14739.13
G1 X179.05 Y154.326 E-.38
; WIPE_END
G1 E-.02 F1800
; layer num/total_layer_count: 8/100
; update layer progress
M73 L8
M991 S0 P7 ;notify layer change
G17
G3 Z1.8 I1.217 J0 P1  F60000
;========Date 20250611========
; SKIPPABLE_START
; SKIPTYPE: timelapse
M622.1 S1 ; for prev firware, default turned on

M1002 judge_flag timelapse_record_flag
M622 J1

M400

 ; timelapse without wipe tower
    M971 S11 C10 O0
    M1004 S5 P1  ; external shutter

M623

; SKIPPABLE_END

; OBJECT_ID: 15
G1 X179.398 Y169.398
G1 Z1.6
G1 E.4 F1800
; FEATURE: Inner wall
G1 F1574
G1 X160.602 Y169.398 E.59805
G1 X160.602 Y150.602 E.59805
G1 X179.398 Y150.602 E.59805
G1 X179.398 Y169.338 E.59614
G1 X179.79 Y169.79 F60000
; FEATURE: Outer wall
; LINE_WIDTH: 0.42
G1 F1574
M204 S5000
G1 X160.21 Y169.79 E.57708
G1 X160.21 Y150.21 E.57708
G1 X179.79 Y150.21 E.57708
G1 X179.79 Y169.73 E.57531
; WIPE_START
G1 F12000
M204 S10000
G1 X178.79 Y169.733 E-.38
; WIPE_END
G1 E-.02 F1800
G17
G3 Z2 I1.217 J.022 P1  F60000
G1 X179.05 Y155.326 Z2
G1 Z1.6
G1 E.4 F1800
; FEATURE: Sparse infill
; LINE_WIDTH: 0.45
G1 F1574
G1 X179.05 Y153.698 E.05181
G1 X176.302 Y150.95 E.12363
G1 X179.05 Y150.95 E.08742
G1 X160.95 Y169.05 E.81442
G1 X160.95 Y166.302 E.08742
G1 X163.698 Y169.05 E.12363
G1 X168.626 Y169.05 E.15681
G1 X179.05 Y158.626 E.46903
G1 X179.05 Y161.374 E.08742
G1 X168.626 Y150.95 E.46902
G1 X171.374 Y150.95 E.08742
G1 X160.95 Y161.374 E.46902
G1 X160.95 Y158.626 E.08742
G1 X171.374 Y169.05 E.46902
G1 X176.302 Y169.05 E.15681
M73 P51 R19
G1 X179.05 Y166.302 E.12363
G1 X179.05 Y169.05 E.08742
G1 X160.95 Y150.95 E.81442
G1 X163.698 Y150.95 E.08742
G1 X160.95 Y153.698 E.12363
G1 X160.95 Y155.326 E.05181
; CHANGE_LAYER
; Z_HEIGHT: 1.8
; LAYER_HEIGHT: 0.2
; WIPE_START
G1 F14739.13
G1 X160.95 Y154.326 E-.38
; WIPE_END
G1 E-.02 F1800
; layer num/total_layer_count: 9/100
; update layer progress
M73 L9
M991 S0 P8 ;notify layer change
G17
G3 Z2 I1.217 J0 P1  F60000
;========Date 20250611========
; SKIPPABLE_START
; SKIPTYPE: timelapse
M622.1 S1 ; for prev firware, default turned on

M1002 judge_flag timelapse_record_flag
M622 J1

M400

 ; timelapse without wipe tower
    M971 S11 C10 O0
    M1004 S5 P1  ; external shutter

M623

; SKIPPABLE_END

; OBJECT_ID: 15
G1 X179.398 Y169.398
G1 Z1.8
G1 E.4 F1800
; FEATURE: Inner wall
G1 F1576
G1 X160.602 Y169.398 E.59805
G1 X160.602 Y150.602 E.59805
G1 X179.398 Y150.602 E.59805
G1 X179.398 Y169.338 E.59614
G1 X179.79 Y169.79 F60000
; FEATURE: Outer wall
; LINE_WIDTH: 0.42
G1 F1576
M204 S5000
G1 X160.21 Y169.79 E.57708
G1 X160.21 Y150.21 E.57708
G1 X179.79 Y150.21 E.57708
G1 X179.79 Y169.73 E.57531
; WIPE_START
G1 F12000
M204 S10000
G1 X178.79 Y169.733 E-.38
; WIPE_END
G1 E-.02 F1800
G17
G3 Z2.2 I.765 J-.947 P1  F60000
G1 X160.95 Y155.326 Z2.2
G1 Z1.8
G1 E.4 F1800
; FEATURE: Sparse infill
; LINE_WIDTH: 0.45
G1 F1576
G1 X160.95 Y153.698 E.05181
G1 X163.698 Y150.95 E.12363
G1 X160.95 Y150.95 E.08742
G1 X179.05 Y169.05 E.81442
G1 X179.05 Y166.302 E.08742
G1 X176.302 Y169.05 E.12363
G1 X171.374 Y169.05 E.15681
G1 X160.95 Y158.626 E.46902
G1 X160.95 Y161.374 E.08742
G1 X171.374 Y150.95 E.46902
G1 X168.626 Y150.95 E.08742
G1 X179.05 Y161.374 E.46902
G1 X179.05 Y158.626 E.08742
G1 X168.626 Y169.05 E.46903
G1 X163.698 Y169.05 E.15681
G1 X160.95 Y166.302 E.12363
G1 X160.95 Y169.05 E.08742
G1 X179.05 Y150.95 E.81442
G1 X176.302 Y150.95 E.08742
G1 X179.05 Y153.698 E.12363
G1 X179.05 Y155.326 E.05181
; CHANGE_LAYER
; Z_HEIGHT: 2
; LAYER_HEIGHT: 0.2
; WIPE_START
G1 F14739.13
G1 X179.05 Y154.326 E-.38
; WIPE_END
G1 E-.02 F1800
; layer num/total_layer_count: 10/100
; update layer progress
M73 L10
M991 S0 P9 ;notify layer change
G17
G3 Z2.2 I1.217 J0 P1  F60000
;========Date 20250611========
; SKIPPABLE_START
; SKIPTYPE: timelapse
M622.1 S1 ; for prev firware, default turned on

M1002 judge_flag timelapse_record_flag
M622 J1

M400

 ; timelapse without wipe tower
    M971 S11 C10 O0
    M1004 S5 P1  ; external shutter

M623

; SKIPPABLE_END

; OBJECT_ID: 15
G1 X179.398 Y169.398
G1 Z2
G1 E.4 F1800
; FEATURE: Inner wall
G1 F1574
G1 X160.602 Y169.398 E.59805
G1 X160.602 Y150.602 E.59805
G1 X179.398 Y150.602 E.59805
G1 X179.398 Y169.338 E.59614
G1 X179.79 Y169.79 F60000
; FEATURE: Outer wall
; LINE_WIDTH: 0.42
G1 F1574
M204 S5000
G1 X160.21 Y169.79 E.57708
G1 X160.21 Y150.21 E.57708
G1 X179.79 Y150.21 E.57708
G1 X179.79 Y169.73 E.57531
; WIPE_START
G1 F12000
M204 S10000
G1 X178.79 Y169.733 E-.38
; WIPE_END
G1 E-.02 F1800
G17
G3 Z2.4 I1.217 J.022 P1  F60000
G1 X179.05 Y155.326 Z2.4
G1 Z2
G1 E.4 F1800
; FEATURE: Sparse infill
; LINE_WIDTH: 0.45
G1 F1574
G1 X179.05 Y153.698 E.05181
G1 X176.302 Y150.95 E.12363
G1 X179.05 Y150.95 E.08742
G1 X160.95 Y169.05 E.81442
G1 X160.95 Y166.302 E.08742
G1 X163.698 Y169.05 E.12363
G1 X168.626 Y169.05 E.15681
M73 P51 R18
G1 X179.05 Y158.626 E.46903
G1 X179.05 Y161.374 E.08742
G1 X168.626 Y150.95 E.46902
G1 X171.374 Y150.95 E.08742
G1 X160.95 Y161.374 E.46902
G1 X160.95 Y158.626 E.08742
M73 P52 R18
G1 X171.374 Y169.05 E.46902
G1 X176.302 Y169.05 E.15681
G1 X179.05 Y166.302 E.12363
G1 X179.05 Y169.05 E.08742
G1 X160.95 Y150.95 E.81442
G1 X163.698 Y150.95 E.08742
G1 X160.95 Y153.698 E.12363
G1 X160.95 Y155.326 E.05181
; CHANGE_LAYER
; Z_HEIGHT: 2.2
; LAYER_HEIGHT: 0.2
; WIPE_START
G1 F14739.13
G1 X160.95 Y154.326 E-.38
; WIPE_END
G1 E-.02 F1800
; layer num/total_layer_count: 11/100
; update layer progress
M73 L11
M991 S0 P10 ;notify layer change
G17
G3 Z2.4 I1.217 J0 P1  F60000
;========Date 20250611========
; SKIPPABLE_START
; SKIPTYPE: timelapse
M622.1 S1 ; for prev firware, default turned on

M1002 judge_flag timelapse_record_flag
M622 J1

M400

 ; timelapse without wipe tower
    M971 S11 C10 O0
    M1004 S5 P1  ; external shutter

M623

; SKIPPABLE_END

; OBJECT_ID: 15
G1 X179.398 Y169.398
G1 Z2.2
G1 E.4 F1800
; FEATURE: Inner wall
G1 F1576
G1 X160.602 Y169.398 E.59805
G1 X160.602 Y150.602 E.59805
G1 X179.398 Y150.602 E.59805
G1 X179.398 Y169.338 E.59614
G1 X179.79 Y169.79 F60000
; FEATURE: Outer wall
; LINE_WIDTH: 0.42
G1 F1576
M204 S5000
G1 X160.21 Y169.79 E.57708
G1 X160.21 Y150.21 E.57708
G1 X179.79 Y150.21 E.57708
G1 X179.79 Y169.73 E.57531
; WIPE_START
G1 F12000
M204 S10000
G1 X178.79 Y169.733 E-.38
; WIPE_END
G1 E-.02 F1800
G17
G3 Z2.6 I.765 J-.947 P1  F60000
G1 X160.95 Y155.326 Z2.6
G1 Z2.2
G1 E.4 F1800
; FEATURE: Sparse infill
; LINE_WIDTH: 0.45
G1 F1576
G1 X160.95 Y153.698 E.05181
G1 X163.698 Y150.95 E.12363
G1 X160.95 Y150.95 E.08742
G1 X179.05 Y169.05 E.81442
G1 X179.05 Y166.302 E.08742
G1 X176.302 Y169.05 E.12363
G1 X171.374 Y169.05 E.15681
G1 X160.95 Y158.626 E.46902
G1 X160.95 Y161.374 E.08742
G1 X171.374 Y150.95 E.46902
G1 X168.626 Y150.95 E.08742
G1 X179.05 Y161.374 E.46902
G1 X179.05 Y158.626 E.08742
G1 X168.626 Y169.05 E.46903
G1 X163.698 Y169.05 E.15681
G1 X160.95 Y166.302 E.12363
G1 X160.95 Y169.05 E.08742
G1 X179.05 Y150.95 E.81442
G1 X176.302 Y150.95 E.08742
G1 X179.05 Y153.698 E.12363
G1 X179.05 Y155.326 E.05181
; CHANGE_LAYER
; Z_HEIGHT: 2.4
; LAYER_HEIGHT: 0.2
; WIPE_START
G1 F14739.13
G1 X179.05 Y154.326 E-.38
; WIPE_END
G1 E-.02 F1800
; layer num/total_layer_count: 12/100
; update layer progress
M73 L12
M991 S0 P11 ;notify layer change
G17
G3 Z2.6 I1.217 J0 P1  F60000
;========Date 20250611========
; SKIPPABLE_START
; SKIPTYPE: timelapse
M622.1 S1 ; for prev firware, default turned on

M1002 judge_flag timelapse_record_flag
M622 J1

M400

 ; timelapse without wipe tower
    M971 S11 C10 O0
    M1004 S5 P1  ; external shutter

M623

; SKIPPABLE_END

; OBJECT_ID: 15
G1 X179.398 Y169.398
G1 Z2.4
G1 E.4 F1800
; FEATURE: Inner wall
G1 F1574
G1 X160.602 Y169.398 E.59805
G1 X160.602 Y150.602 E.59805
G1 X179.398 Y150.602 E.59805
G1 X179.398 Y169.338 E.59614
G1 X179.79 Y169.79 F60000
; FEATURE: Outer wall
; LINE_WIDTH: 0.42
G1 F1574
M204 S5000
G1 X160.21 Y169.79 E.57708
G1 X160.21 Y150.21 E.57708
G1 X179.79 Y150.21 E.57708
G1 X179.79 Y169.73 E.57531
; WIPE_START
G1 F12000
M204 S10000
G1 X178.79 Y169.733 E-.38
; WIPE_END
G1 E-.02 F1800
G17
G3 Z2.8 I1.217 J.022 P1  F60000
G1 X179.05 Y155.326 Z2.8
G1 Z2.4
G1 E.4 F1800
; FEATURE: Sparse infill
; LINE_WIDTH: 0.45
G1 F1574
G1 X179.05 Y153.698 E.05181
G1 X176.302 Y150.95 E.12363
G1 X179.05 Y150.95 E.08742
G1 X160.95 Y169.05 E.81442
G1 X160.95 Y166.302 E.08742
G1 X163.698 Y169.05 E.12363
G1 X168.626 Y169.05 E.15681
G1 X179.05 Y158.626 E.46903
G1 X179.05 Y161.374 E.08742
M73 P53 R18
G1 X168.626 Y150.95 E.46902
G1 X171.374 Y150.95 E.08742
G1 X160.95 Y161.374 E.46902
G1 X160.95 Y158.626 E.08742
G1 X171.374 Y169.05 E.46902
G1 X176.302 Y169.05 E.15681
G1 X179.05 Y166.302 E.12363
G1 X179.05 Y169.05 E.08742
G1 X160.95 Y150.95 E.81442
G1 X163.698 Y150.95 E.08742
G1 X160.95 Y153.698 E.12363
G1 X160.95 Y155.326 E.05181
; CHANGE_LAYER
; Z_HEIGHT: 2.6
; LAYER_HEIGHT: 0.2
; WIPE_START
G1 F14739.13
G1 X160.95 Y154.326 E-.38
; WIPE_END
G1 E-.02 F1800
; layer num/total_layer_count: 13/100
; update layer progress
M73 L13
M991 S0 P12 ;notify layer change
G17
G3 Z2.8 I1.217 J0 P1  F60000
;========Date 20250611========
; SKIPPABLE_START
; SKIPTYPE: timelapse
M622.1 S1 ; for prev firware, default turned on

M1002 judge_flag timelapse_record_flag
M622 J1

M400

 ; timelapse without wipe tower
    M971 S11 C10 O0
    M1004 S5 P1  ; external shutter

M623

; SKIPPABLE_END

; OBJECT_ID: 15
G1 X179.398 Y169.398
G1 Z2.6
G1 E.4 F1800
; FEATURE: Inner wall
G1 F1576
G1 X160.602 Y169.398 E.59805
G1 X160.602 Y150.602 E.59805
G1 X179.398 Y150.602 E.59805
G1 X179.398 Y169.338 E.59614
G1 X179.79 Y169.79 F60000
; FEATURE: Outer wall
; LINE_WIDTH: 0.42
G1 F1576
M204 S5000
G1 X160.21 Y169.79 E.57708
G1 X160.21 Y150.21 E.57708
G1 X179.79 Y150.21 E.57708
G1 X179.79 Y169.73 E.57531
; WIPE_START
G1 F12000
M204 S10000
G1 X178.79 Y169.733 E-.38
; WIPE_END
G1 E-.02 F1800
G17
G3 Z3 I.765 J-.947 P1  F60000
G1 X160.95 Y155.326 Z3
G1 Z2.6
G1 E.4 F1800
; FEATURE: Sparse infill
; LINE_WIDTH: 0.45
G1 F1576
G1 X160.95 Y153.698 E.05181
G1 X163.698 Y150.95 E.12363
G1 X160.95 Y150.95 E.08742
G1 X179.05 Y169.05 E.81442
G1 X179.05 Y166.302 E.08742
G1 X176.302 Y169.05 E.12363
G1 X171.374 Y169.05 E.15681
G1 X160.95 Y158.626 E.46902
G1 X160.95 Y161.374 E.08742
G1 X171.374 Y150.95 E.46902
G1 X168.626 Y150.95 E.08742
G1 X179.05 Y161.374 E.46902
G1 X179.05 Y158.626 E.08742
G1 X168.626 Y169.05 E.46903
G1 X163.698 Y169.05 E.15681
G1 X160.95 Y166.302 E.12363
G1 X160.95 Y169.05 E.08742
G1 X179.05 Y150.95 E.81442
G1 X176.302 Y150.95 E.08742
G1 X179.05 Y153.698 E.12363
G1 X179.05 Y155.326 E.05181
; CHANGE_LAYER
; Z_HEIGHT: 2.8
; LAYER_HEIGHT: 0.2
; WIPE_START
G1 F14739.13
G1 X179.05 Y154.326 E-.38
; WIPE_END
G1 E-.02 F1800
; layer num/total_layer_count: 14/100
; update layer progress
M73 L14
M991 S0 P13 ;notify layer change
G17
G3 Z3 I1.217 J0 P1  F60000
;========Date 20250611========
; SKIPPABLE_START
; SKIPTYPE: timelapse
M622.1 S1 ; for prev firware, default turned on

M1002 judge_flag timelapse_record_flag
M622 J1

M400

 ; timelapse without wipe tower
    M971 S11 C10 O0
    M1004 S5 P1  ; external shutter

M623

; SKIPPABLE_END

; OBJECT_ID: 15
G1 X179.398 Y169.398
G1 Z2.8
G1 E.4 F1800
; FEATURE: Inner wall
G1 F1574
G1 X160.602 Y169.398 E.59805
G1 X160.602 Y150.602 E.59805
G1 X179.398 Y150.602 E.59805
G1 X179.398 Y169.338 E.59614
G1 X179.79 Y169.79 F60000
; FEATURE: Outer wall
; LINE_WIDTH: 0.42
G1 F1574
M204 S5000
G1 X160.21 Y169.79 E.57708
G1 X160.21 Y150.21 E.57708
G1 X179.79 Y150.21 E.57708
G1 X179.79 Y169.73 E.57531
; WIPE_START
G1 F12000
M204 S10000
G1 X178.79 Y169.733 E-.38
; WIPE_END
G1 E-.02 F1800
G17
G3 Z3.2 I1.217 J.022 P1  F60000
G1 X179.05 Y155.326 Z3.2
G1 Z2.8
G1 E.4 F1800
; FEATURE: Sparse infill
; LINE_WIDTH: 0.45
G1 F1574
G1 X179.05 Y153.698 E.05181
G1 X176.302 Y150.95 E.12363
G1 X179.05 Y150.95 E.08742
G1 X160.95 Y169.05 E.81442
G1 X160.95 Y166.302 E.08742
G1 X163.698 Y169.05 E.12363
G1 X168.626 Y169.05 E.15681
M73 P54 R18
G1 X179.05 Y158.626 E.46903
G1 X179.05 Y161.374 E.08742
G1 X168.626 Y150.95 E.46902
G1 X171.374 Y150.95 E.08742
G1 X160.95 Y161.374 E.46902
G1 X160.95 Y158.626 E.08742
G1 X171.374 Y169.05 E.46902
G1 X176.302 Y169.05 E.15681
G1 X179.05 Y166.302 E.12363
G1 X179.05 Y169.05 E.08742
G1 X160.95 Y150.95 E.81442
G1 X163.698 Y150.95 E.08742
G1 X160.95 Y153.698 E.12363
G1 X160.95 Y155.326 E.05181
; CHANGE_LAYER
; Z_HEIGHT: 3
; LAYER_HEIGHT: 0.2
; WIPE_START
G1 F14739.13
G1 X160.95 Y154.326 E-.38
; WIPE_END
G1 E-.02 F1800
; layer num/total_layer_count: 15/100
; update layer progress
M73 L15
M991 S0 P14 ;notify layer change
G17
G3 Z3.2 I1.217 J0 P1  F60000
;========Date 20250611========
; SKIPPABLE_START
; SKIPTYPE: timelapse
M622.1 S1 ; for prev firware, default turned on

M1002 judge_flag timelapse_record_flag
M622 J1

M400

 ; timelapse without wipe tower
    M971 S11 C10 O0
    M1004 S5 P1  ; external shutter

M623

; SKIPPABLE_END

; OBJECT_ID: 15
G1 X179.398 Y169.398
G1 Z3
G1 E.4 F1800
; FEATURE: Inner wall
G1 F1576
G1 X160.602 Y169.398 E.59805
G1 X160.602 Y150.602 E.59805
G1 X179.398 Y150.602 E.59805
G1 X179.398 Y169.338 E.59614
G1 X179.79 Y169.79 F60000
; FEATURE: Outer wall
; LINE_WIDTH: 0.42
G1 F1576
M204 S5000
G1 X160.21 Y169.79 E.57708
G1 X160.21 Y150.21 E.57708
G1 X179.79 Y150.21 E.57708
G1 X179.79 Y169.73 E.57531
; WIPE_START
G1 F12000
M204 S10000
G1 X178.79 Y169.733 E-.38
; WIPE_END
M73 P54 R17
G1 E-.02 F1800
G17
G3 Z3.4 I.765 J-.947 P1  F60000
G1 X160.95 Y155.326 Z3.4
G1 Z3
G1 E.4 F1800
; FEATURE: Sparse infill
; LINE_WIDTH: 0.45
G1 F1576
G1 X160.95 Y153.698 E.05181
G1 X163.698 Y150.95 E.12363
G1 X160.95 Y150.95 E.08742
G1 X179.05 Y169.05 E.81442
G1 X179.05 Y166.302 E.08742
G1 X176.302 Y169.05 E.12363
G1 X171.374 Y169.05 E.15681
G1 X160.95 Y158.626 E.46902
G1 X160.95 Y161.374 E.08742
G1 X171.374 Y150.95 E.46902
G1 X168.626 Y150.95 E.08742
G1 X179.05 Y161.374 E.46902
G1 X179.05 Y158.626 E.08742
G1 X168.626 Y169.05 E.46903
G1 X163.698 Y169.05 E.15681
G1 X160.95 Y166.302 E.12363
G1 X160.95 Y169.05 E.08742
G1 X179.05 Y150.95 E.81442
G1 X176.302 Y150.95 E.08742
G1 X179.05 Y153.698 E.12363
G1 X179.05 Y155.326 E.05181
; CHANGE_LAYER
; Z_HEIGHT: 3.2
; LAYER_HEIGHT: 0.2
; WIPE_START
G1 F14739.13
G1 X179.05 Y154.326 E-.38
; WIPE_END
G1 E-.02 F1800
; layer num/total_layer_count: 16/100
; update layer progress
M73 L16
M991 S0 P15 ;notify layer change
G17
G3 Z3.4 I1.217 J0 P1  F60000
;========Date 20250611========
; SKIPPABLE_START
; SKIPTYPE: timelapse
M622.1 S1 ; for prev firware, default turned on

M1002 judge_flag timelapse_record_flag
M622 J1

M400

 ; timelapse without wipe tower
    M971 S11 C10 O0
    M1004 S5 P1  ; external shutter

M623

; SKIPPABLE_END

; OBJECT_ID: 15
G1 X179.398 Y169.398
G1 Z3.2
G1 E.4 F1800
; FEATURE: Inner wall
G1 F1574
G1 X160.602 Y169.398 E.59805
G1 X160.602 Y150.602 E.59805
G1 X179.398 Y150.602 E.59805
G1 X179.398 Y169.338 E.59614
G1 X179.79 Y169.79 F60000
; FEATURE: Outer wall
; LINE_WIDTH: 0.42
G1 F1574
M204 S5000
G1 X160.21 Y169.79 E.57708
G1 X160.21 Y150.21 E.57708
G1 X179.79 Y150.21 E.57708
G1 X179.79 Y169.73 E.57531
; WIPE_START
G1 F12000
M204 S10000
G1 X178.79 Y169.733 E-.38
; WIPE_END
G1 E-.02 F1800
G17
M73 P55 R17
G3 Z3.6 I1.217 J.022 P1  F60000
G1 X179.05 Y155.326 Z3.6
G1 Z3.2
G1 E.4 F1800
; FEATURE: Sparse infill
; LINE_WIDTH: 0.45
G1 F1574
G1 X179.05 Y153.698 E.05181
G1 X176.302 Y150.95 E.12363
G1 X179.05 Y150.95 E.08742
G1 X160.95 Y169.05 E.81442
G1 X160.95 Y166.302 E.08742
G1 X163.698 Y169.05 E.12363
G1 X168.626 Y169.05 E.15681
G1 X179.05 Y158.626 E.46903
G1 X179.05 Y161.374 E.08742
G1 X168.626 Y150.95 E.46902
G1 X171.374 Y150.95 E.08742
G1 X160.95 Y161.374 E.46902
G1 X160.95 Y158.626 E.08742
G1 X171.374 Y169.05 E.46902
G1 X176.302 Y169.05 E.15681
G1 X179.05 Y166.302 E.12363
G1 X179.05 Y169.05 E.08742
G1 X160.95 Y150.95 E.81442
G1 X163.698 Y150.95 E.08742
G1 X160.95 Y153.698 E.12363
G1 X160.95 Y155.326 E.05181
; CHANGE_LAYER
; Z_HEIGHT: 3.4
; LAYER_HEIGHT: 0.2
; WIPE_START
G1 F14739.13
G1 X160.95 Y154.326 E-.38
; WIPE_END
G1 E-.02 F1800
; layer num/total_layer_count: 17/100
; update layer progress
M73 L17
M991 S0 P16 ;notify layer change
G17
G3 Z3.6 I1.217 J0 P1  F60000
;========Date 20250611========
; SKIPPABLE_START
; SKIPTYPE: timelapse
M622.1 S1 ; for prev firware, default turned on

M1002 judge_flag timelapse_record_flag
M622 J1

M400

 ; timelapse without wipe tower
    M971 S11 C10 O0
    M1004 S5 P1  ; external shutter

M623

; SKIPPABLE_END

; OBJECT_ID: 15
G1 X179.398 Y169.398
G1 Z3.4
G1 E.4 F1800
; FEATURE: Inner wall
G1 F1576
G1 X160.602 Y169.398 E.59805
G1 X160.602 Y150.602 E.59805
G1 X179.398 Y150.602 E.59805
G1 X179.398 Y169.338 E.59614
G1 X179.79 Y169.79 F60000
; FEATURE: Outer wall
; LINE_WIDTH: 0.42
G1 F1576
M204 S5000
G1 X160.21 Y169.79 E.57708
G1 X160.21 Y150.21 E.57708
G1 X179.79 Y150.21 E.57708
G1 X179.79 Y169.73 E.57531
; WIPE_START
G1 F12000
M204 S10000
G1 X178.79 Y169.733 E-.38
; WIPE_END
G1 E-.02 F1800
G17
G3 Z3.8 I.765 J-.947 P1  F60000
G1 X160.95 Y155.326 Z3.8
G1 Z3.4
G1 E.4 F1800
; FEATURE: Sparse infill
; LINE_WIDTH: 0.45
G1 F1576
G1 X160.95 Y153.698 E.05181
G1 X163.698 Y150.95 E.12363
G1 X160.95 Y150.95 E.08742
G1 X179.05 Y169.05 E.81442
G1 X179.05 Y166.302 E.08742
G1 X176.302 Y169.05 E.12363
G1 X171.374 Y169.05 E.15681
G1 X160.95 Y158.626 E.46902
G1 X160.95 Y161.374 E.08742
G1 X171.374 Y150.95 E.46902
G1 X168.626 Y150.95 E.08742
G1 X179.05 Y161.374 E.46902
G1 X179.05 Y158.626 E.08742
G1 X168.626 Y169.05 E.46903
G1 X163.698 Y169.05 E.15681
G1 X160.95 Y166.302 E.12363
G1 X160.95 Y169.05 E.08742
G1 X179.05 Y150.95 E.81442
G1 X176.302 Y150.95 E.08742
G1 X179.05 Y153.698 E.12363
G1 X179.05 Y155.326 E.05181
; CHANGE_LAYER
; Z_HEIGHT: 3.6
; LAYER_HEIGHT: 0.2
; WIPE_START
G1 F14739.13
G1 X179.05 Y154.326 E-.38
; WIPE_END
G1 E-.02 F1800
; layer num/total_layer_count: 18/100
; update layer progress
M73 L18
M991 S0 P17 ;notify layer change
G17
G3 Z3.8 I1.217 J0 P1  F60000
;========Date 20250611========
; SKIPPABLE_START
; SKIPTYPE: timelapse
M622.1 S1 ; for prev firware, default turned on

M1002 judge_flag timelapse_record_flag
M622 J1

M400

 ; timelapse without wipe tower
    M971 S11 C10 O0
    M1004 S5 P1  ; external shutter

M623

; SKIPPABLE_END

; OBJECT_ID: 15
G1 X179.398 Y169.398
G1 Z3.6
G1 E.4 F1800
; FEATURE: Inner wall
G1 F1574
G1 X160.602 Y169.398 E.59805
G1 X160.602 Y150.602 E.59805
G1 X179.398 Y150.602 E.59805
G1 X179.398 Y169.338 E.59614
G1 X179.79 Y169.79 F60000
; FEATURE: Outer wall
; LINE_WIDTH: 0.42
G1 F1574
M204 S5000
G1 X160.21 Y169.79 E.57708
G1 X160.21 Y150.21 E.57708
G1 X179.79 Y150.21 E.57708
G1 X179.79 Y169.73 E.57531
; WIPE_START
G1 F12000
M204 S10000
G1 X178.79 Y169.733 E-.38
; WIPE_END
M73 P56 R17
G1 E-.02 F1800
G17
G3 Z4 I1.217 J.022 P1  F60000
G1 X179.05 Y155.326 Z4
G1 Z3.6
G1 E.4 F1800
; FEATURE: Sparse infill
; LINE_WIDTH: 0.45
G1 F1574
G1 X179.05 Y153.698 E.05181
G1 X176.302 Y150.95 E.12363
G1 X179.05 Y150.95 E.08742
G1 X160.95 Y169.05 E.81442
G1 X160.95 Y166.302 E.08742
G1 X163.698 Y169.05 E.12363
G1 X168.626 Y169.05 E.15681
G1 X179.05 Y158.626 E.46903
G1 X179.05 Y161.374 E.08742
G1 X168.626 Y150.95 E.46902
G1 X171.374 Y150.95 E.08742
G1 X160.95 Y161.374 E.46902
G1 X160.95 Y158.626 E.08742
G1 X171.374 Y169.05 E.46902
G1 X176.302 Y169.05 E.15681
G1 X179.05 Y166.302 E.12363
G1 X179.05 Y169.05 E.08742
G1 X160.95 Y150.95 E.81442
G1 X163.698 Y150.95 E.08742
G1 X160.95 Y153.698 E.12363
G1 X160.95 Y155.326 E.05181
; CHANGE_LAYER
; Z_HEIGHT: 3.8
; LAYER_HEIGHT: 0.2
; WIPE_START
G1 F14739.13
G1 X160.95 Y154.326 E-.38
; WIPE_END
G1 E-.02 F1800
; layer num/total_layer_count: 19/100
; update layer progress
M73 L19
M991 S0 P18 ;notify layer change
G17
G3 Z4 I1.217 J0 P1  F60000
;========Date 20250611========
; SKIPPABLE_START
; SKIPTYPE: timelapse
M622.1 S1 ; for prev firware, default turned on

M1002 judge_flag timelapse_record_flag
M622 J1

M400

 ; timelapse without wipe tower
    M971 S11 C10 O0
    M1004 S5 P1  ; external shutter

M623

; SKIPPABLE_END

; OBJECT_ID: 15
G1 X179.398 Y169.398
G1 Z3.8
G1 E.4 F1800
; FEATURE: Inner wall
G1 F1576
G1 X160.602 Y169.398 E.59805
G1 X160.602 Y150.602 E.59805
G1 X179.398 Y150.602 E.59805
G1 X179.398 Y169.338 E.59614
G1 X179.79 Y169.79 F60000
; FEATURE: Outer wall
; LINE_WIDTH: 0.42
G1 F1576
M204 S5000
G1 X160.21 Y169.79 E.57708
G1 X160.21 Y150.21 E.57708
G1 X179.79 Y150.21 E.57708
G1 X179.79 Y169.73 E.57531
; WIPE_START
G1 F12000
M204 S10000
G1 X178.79 Y169.733 E-.38
; WIPE_END
G1 E-.02 F1800
G17
G3 Z4.2 I.765 J-.947 P1  F60000
G1 X160.95 Y155.326 Z4.2
G1 Z3.8
G1 E.4 F1800
; FEATURE: Sparse infill
; LINE_WIDTH: 0.45
G1 F1576
G1 X160.95 Y153.698 E.05181
G1 X163.698 Y150.95 E.12363
G1 X160.95 Y150.95 E.08742
G1 X179.05 Y169.05 E.81442
G1 X179.05 Y166.302 E.08742
G1 X176.302 Y169.05 E.12363
G1 X171.374 Y169.05 E.15681
G1 X160.95 Y158.626 E.46902
G1 X160.95 Y161.374 E.08742
G1 X171.374 Y150.95 E.46902
G1 X168.626 Y150.95 E.08742
G1 X179.05 Y161.374 E.46902
G1 X179.05 Y158.626 E.08742
G1 X168.626 Y169.05 E.46903
G1 X163.698 Y169.05 E.15681
G1 X160.95 Y166.302 E.12363
G1 X160.95 Y169.05 E.08742
G1 X179.05 Y150.95 E.81442
G1 X176.302 Y150.95 E.08742
G1 X179.05 Y153.698 E.12363
G1 X179.05 Y155.326 E.05181
; CHANGE_LAYER
; Z_HEIGHT: 4
; LAYER_HEIGHT: 0.2
; WIPE_START
G1 F14739.13
G1 X179.05 Y154.326 E-.38
; WIPE_END
G1 E-.02 F1800
; layer num/total_layer_count: 20/100
; update layer progress
M73 L20
M991 S0 P19 ;notify layer change
G17
G3 Z4.2 I1.217 J0 P1  F60000
;========Date 20250611========
; SKIPPABLE_START
; SKIPTYPE: timelapse
M622.1 S1 ; for prev firware, default turned on

M1002 judge_flag timelapse_record_flag
M622 J1

M400

 ; timelapse without wipe tower
    M971 S11 C10 O0
    M1004 S5 P1  ; external shutter

M623

; SKIPPABLE_END

; OBJECT_ID: 15
G1 X179.398 Y169.398
G1 Z4
G1 E.4 F1800
; FEATURE: Inner wall
G1 F1574
G1 X160.602 Y169.398 E.59805
G1 X160.602 Y150.602 E.59805
G1 X179.398 Y150.602 E.59805
G1 X179.398 Y169.338 E.59614
G1 X179.79 Y169.79 F60000
; FEATURE: Outer wall
; LINE_WIDTH: 0.42
G1 F1574
M204 S5000
G1 X160.21 Y169.79 E.57708
G1 X160.21 Y150.21 E.57708
G1 X179.79 Y150.21 E.57708
G1 X179.79 Y169.73 E.57531
; WIPE_START
M73 P57 R16
G1 F12000
M204 S10000
G1 X178.79 Y169.733 E-.38
; WIPE_END
G1 E-.02 F1800
G17
G3 Z4.4 I1.217 J.022 P1  F60000
G1 X179.05 Y155.326 Z4.4
G1 Z4
G1 E.4 F1800
; FEATURE: Sparse infill
; LINE_WIDTH: 0.45
G1 F1574
G1 X179.05 Y153.698 E.05181
G1 X176.302 Y150.95 E.12363
G1 X179.05 Y150.95 E.08742
G1 X160.95 Y169.05 E.81442
G1 X160.95 Y166.302 E.08742
G1 X163.698 Y169.05 E.12363
G1 X168.626 Y169.05 E.15681
G1 X179.05 Y158.626 E.46903
G1 X179.05 Y161.374 E.08742
G1 X168.626 Y150.95 E.46902
G1 X171.374 Y150.95 E.08742
G1 X160.95 Y161.374 E.46902
G1 X160.95 Y158.626 E.08742
G1 X171.374 Y169.05 E.46902
G1 X176.302 Y169.05 E.15681
G1 X179.05 Y166.302 E.12363
G1 X179.05 Y169.05 E.08742
G1 X160.95 Y150.95 E.81442
G1 X163.698 Y150.95 E.08742
G1 X160.95 Y153.698 E.12363
G1 X160.95 Y155.326 E.05181
; CHANGE_LAYER
; Z_HEIGHT: 4.2
; LAYER_HEIGHT: 0.2
; WIPE_START
G1 F14739.13
G1 X160.95 Y154.326 E-.38
; WIPE_END
G1 E-.02 F1800
; layer num/total_layer_count: 21/100
; update layer progress
M73 L21
M991 S0 P20 ;notify layer change
G17
G3 Z4.4 I1.217 J0 P1  F60000
;========Date 20250611========
; SKIPPABLE_START
; SKIPTYPE: timelapse
M622.1 S1 ; for prev firware, default turned on

M1002 judge_flag timelapse_record_flag
M622 J1

M400

 ; timelapse without wipe tower
    M971 S11 C10 O0
    M1004 S5 P1  ; external shutter

M623

; SKIPPABLE_END

; OBJECT_ID: 15
G1 X179.398 Y169.398
G1 Z4.2
G1 E.4 F1800
; FEATURE: Inner wall
G1 F1576
G1 X160.602 Y169.398 E.59805
G1 X160.602 Y150.602 E.59805
G1 X179.398 Y150.602 E.59805
G1 X179.398 Y169.338 E.59614
G1 X179.79 Y169.79 F60000
; FEATURE: Outer wall
; LINE_WIDTH: 0.42
G1 F1576
M204 S5000
G1 X160.21 Y169.79 E.57708
G1 X160.21 Y150.21 E.57708
G1 X179.79 Y150.21 E.57708
G1 X179.79 Y169.73 E.57531
; WIPE_START
G1 F12000
M204 S10000
G1 X178.79 Y169.733 E-.38
; WIPE_END
G1 E-.02 F1800
G17
G3 Z4.6 I.765 J-.947 P1  F60000
G1 X160.95 Y155.326 Z4.6
G1 Z4.2
G1 E.4 F1800
; FEATURE: Sparse infill
; LINE_WIDTH: 0.45
G1 F1576
G1 X160.95 Y153.698 E.05181
G1 X163.698 Y150.95 E.12363
G1 X160.95 Y150.95 E.08742
G1 X179.05 Y169.05 E.81442
G1 X179.05 Y166.302 E.08742
G1 X176.302 Y169.05 E.12363
G1 X171.374 Y169.05 E.15681
G1 X160.95 Y158.626 E.46902
G1 X160.95 Y161.374 E.08742
G1 X171.374 Y150.95 E.46902
G1 X168.626 Y150.95 E.08742
G1 X179.05 Y161.374 E.46902
G1 X179.05 Y158.626 E.08742
G1 X168.626 Y169.05 E.46903
G1 X163.698 Y169.05 E.15681
G1 X160.95 Y166.302 E.12363
G1 X160.95 Y169.05 E.08742
G1 X179.05 Y150.95 E.81442
G1 X176.302 Y150.95 E.08742
G1 X179.05 Y153.698 E.12363
G1 X179.05 Y155.326 E.05181
; CHANGE_LAYER
; Z_HEIGHT: 4.4
; LAYER_HEIGHT: 0.2
; WIPE_START
G1 F14739.13
G1 X179.05 Y154.326 E-.38
; WIPE_END
G1 E-.02 F1800
; layer num/total_layer_count: 22/100
; update layer progress
M73 L22
M991 S0 P21 ;notify layer change
G17
G3 Z4.6 I1.217 J0 P1  F60000
;========Date 20250611========
; SKIPPABLE_START
; SKIPTYPE: timelapse
M622.1 S1 ; for prev firware, default turned on

M1002 judge_flag timelapse_record_flag
M622 J1

M400

 ; timelapse without wipe tower
    M971 S11 C10 O0
    M1004 S5 P1  ; external shutter

M623

; SKIPPABLE_END

; OBJECT_ID: 15
G1 X179.398 Y169.398
G1 Z4.4
G1 E.4 F1800
; FEATURE: Inner wall
G1 F1574
G1 X160.602 Y169.398 E.59805
G1 X160.602 Y150.602 E.59805
G1 X179.398 Y150.602 E.59805
G1 X179.398 Y169.338 E.59614
G1 X179.79 Y169.79 F60000
; FEATURE: Outer wall
; LINE_WIDTH: 0.42
G1 F1574
M204 S5000
G1 X160.21 Y169.79 E.57708
M73 P58 R16
G1 X160.21 Y150.21 E.57708
G1 X179.79 Y150.21 E.57708
G1 X179.79 Y169.73 E.57531
; WIPE_START
G1 F12000
M204 S10000
G1 X178.79 Y169.733 E-.38
; WIPE_END
G1 E-.02 F1800
G17
G3 Z4.8 I1.217 J.022 P1  F60000
G1 X179.05 Y155.326 Z4.8
G1 Z4.4
G1 E.4 F1800
; FEATURE: Sparse infill
; LINE_WIDTH: 0.45
G1 F1574
G1 X179.05 Y153.698 E.05181
G1 X176.302 Y150.95 E.12363
G1 X179.05 Y150.95 E.08742
G1 X160.95 Y169.05 E.81442
G1 X160.95 Y166.302 E.08742
G1 X163.698 Y169.05 E.12363
G1 X168.626 Y169.05 E.15681
G1 X179.05 Y158.626 E.46903
G1 X179.05 Y161.374 E.08742
G1 X168.626 Y150.95 E.46902
G1 X171.374 Y150.95 E.08742
G1 X160.95 Y161.374 E.46902
G1 X160.95 Y158.626 E.08742
G1 X171.374 Y169.05 E.46902
G1 X176.302 Y169.05 E.15681
G1 X179.05 Y166.302 E.12363
G1 X179.05 Y169.05 E.08742
G1 X160.95 Y150.95 E.81442
G1 X163.698 Y150.95 E.08742
G1 X160.95 Y153.698 E.12363
G1 X160.95 Y155.326 E.05181
; CHANGE_LAYER
; Z_HEIGHT: 4.6
; LAYER_HEIGHT: 0.2
; WIPE_START
G1 F14739.13
G1 X160.95 Y154.326 E-.38
; WIPE_END
G1 E-.02 F1800
; layer num/total_layer_count: 23/100
; update layer progress
M73 L23
M991 S0 P22 ;notify layer change
G17
G3 Z4.8 I1.217 J0 P1  F60000
;========Date 20250611========
; SKIPPABLE_START
; SKIPTYPE: timelapse
M622.1 S1 ; for prev firware, default turned on

M1002 judge_flag timelapse_record_flag
M622 J1

M400

 ; timelapse without wipe tower
    M971 S11 C10 O0
    M1004 S5 P1  ; external shutter

M623

; SKIPPABLE_END

; OBJECT_ID: 15
G1 X179.398 Y169.398
G1 Z4.6
G1 E.4 F1800
; FEATURE: Inner wall
G1 F1576
G1 X160.602 Y169.398 E.59805
G1 X160.602 Y150.602 E.59805
G1 X179.398 Y150.602 E.59805
G1 X179.398 Y169.338 E.59614
G1 X179.79 Y169.79 F60000
; FEATURE: Outer wall
; LINE_WIDTH: 0.42
G1 F1576
M204 S5000
G1 X160.21 Y169.79 E.57708
G1 X160.21 Y150.21 E.57708
G1 X179.79 Y150.21 E.57708
G1 X179.79 Y169.73 E.57531
; WIPE_START
G1 F12000
M204 S10000
G1 X178.79 Y169.733 E-.38
; WIPE_END
G1 E-.02 F1800
G17
G3 Z5 I.765 J-.947 P1  F60000
G1 X160.95 Y155.326 Z5
G1 Z4.6
G1 E.4 F1800
; FEATURE: Sparse infill
; LINE_WIDTH: 0.45
G1 F1576
G1 X160.95 Y153.698 E.05181
G1 X163.698 Y150.95 E.12363
G1 X160.95 Y150.95 E.08742
G1 X179.05 Y169.05 E.81442
G1 X179.05 Y166.302 E.08742
G1 X176.302 Y169.05 E.12363
G1 X171.374 Y169.05 E.15681
G1 X160.95 Y158.626 E.46902
G1 X160.95 Y161.374 E.08742
G1 X171.374 Y150.95 E.46902
G1 X168.626 Y150.95 E.08742
G1 X179.05 Y161.374 E.46902
G1 X179.05 Y158.626 E.08742
G1 X168.626 Y169.05 E.46903
G1 X163.698 Y169.05 E.15681
G1 X160.95 Y166.302 E.12363
G1 X160.95 Y169.05 E.08742
G1 X179.05 Y150.95 E.81442
G1 X176.302 Y150.95 E.08742
G1 X179.05 Y153.698 E.12363
G1 X179.05 Y155.326 E.05181
; CHANGE_LAYER
; Z_HEIGHT: 4.8
; LAYER_HEIGHT: 0.2
; WIPE_START
G1 F14739.13
G1 X179.05 Y154.326 E-.38
; WIPE_END
G1 E-.02 F1800
; layer num/total_layer_count: 24/100
; update layer progress
M73 L24
M991 S0 P23 ;notify layer change
G17
G3 Z5 I1.217 J0 P1  F60000
;========Date 20250611========
; SKIPPABLE_START
; SKIPTYPE: timelapse
M622.1 S1 ; for prev firware, default turned on

M1002 judge_flag timelapse_record_flag
M622 J1

M400

 ; timelapse without wipe tower
    M971 S11 C10 O0
    M1004 S5 P1  ; external shutter

M623

; SKIPPABLE_END

; OBJECT_ID: 15
G1 X179.398 Y169.398
G1 Z4.8
G1 E.4 F1800
; FEATURE: Inner wall
G1 F1574
G1 X160.602 Y169.398 E.59805
G1 X160.602 Y150.602 E.59805
G1 X179.398 Y150.602 E.59805
G1 X179.398 Y169.338 E.59614
G1 X179.79 Y169.79 F60000
; FEATURE: Outer wall
; LINE_WIDTH: 0.42
M73 P59 R16
G1 F1574
M204 S5000
G1 X160.21 Y169.79 E.57708
G1 X160.21 Y150.21 E.57708
G1 X179.79 Y150.21 E.57708
G1 X179.79 Y169.73 E.57531
; WIPE_START
G1 F12000
M204 S10000
G1 X178.79 Y169.733 E-.38
; WIPE_END
G1 E-.02 F1800
G17
G3 Z5.2 I1.217 J.022 P1  F60000
G1 X179.05 Y155.326 Z5.2
G1 Z4.8
G1 E.4 F1800
; FEATURE: Sparse infill
; LINE_WIDTH: 0.45
G1 F1574
G1 X179.05 Y153.698 E.05181
G1 X176.302 Y150.95 E.12363
G1 X179.05 Y150.95 E.08742
G1 X160.95 Y169.05 E.81442
G1 X160.95 Y166.302 E.08742
G1 X163.698 Y169.05 E.12363
G1 X168.626 Y169.05 E.15681
G1 X179.05 Y158.626 E.46903
G1 X179.05 Y161.374 E.08742
G1 X168.626 Y150.95 E.46902
G1 X171.374 Y150.95 E.08742
G1 X160.95 Y161.374 E.46902
G1 X160.95 Y158.626 E.08742
G1 X171.374 Y169.05 E.46902
G1 X176.302 Y169.05 E.15681
G1 X179.05 Y166.302 E.12363
G1 X179.05 Y169.05 E.08742
G1 X160.95 Y150.95 E.81442
G1 X163.698 Y150.95 E.08742
G1 X160.95 Y153.698 E.12363
G1 X160.95 Y155.326 E.05181
; CHANGE_LAYER
; Z_HEIGHT: 5
; LAYER_HEIGHT: 0.2
; WIPE_START
G1 F14739.13
G1 X160.95 Y154.326 E-.38
; WIPE_END
G1 E-.02 F1800
; layer num/total_layer_count: 25/100
; update layer progress
M73 L25
M991 S0 P24 ;notify layer change
G17
G3 Z5.2 I1.217 J0 P1  F60000
;========Date 20250611========
; SKIPPABLE_START
; SKIPTYPE: timelapse
M622.1 S1 ; for prev firware, default turned on

M1002 judge_flag timelapse_record_flag
M622 J1

M400

 ; timelapse without wipe tower
    M971 S11 C10 O0
    M1004 S5 P1  ; external shutter

M623

; SKIPPABLE_END

; OBJECT_ID: 15
G1 X179.398 Y169.398
G1 Z5
G1 E.4 F1800
; FEATURE: Inner wall
G1 F1576
G1 X160.602 Y169.398 E.59805
G1 X160.602 Y150.602 E.59805
G1 X179.398 Y150.602 E.59805
G1 X179.398 Y169.338 E.59614
G1 X179.79 Y169.79 F60000
; FEATURE: Outer wall
; LINE_WIDTH: 0.42
M73 P59 R15
G1 F1576
M204 S5000
G1 X160.21 Y169.79 E.57708
G1 X160.21 Y150.21 E.57708
G1 X179.79 Y150.21 E.57708
G1 X179.79 Y169.73 E.57531
; WIPE_START
G1 F12000
M204 S10000
G1 X178.79 Y169.733 E-.38
; WIPE_END
G1 E-.02 F1800
G17
G3 Z5.4 I.765 J-.947 P1  F60000
G1 X160.95 Y155.326 Z5.4
G1 Z5
G1 E.4 F1800
; FEATURE: Sparse infill
; LINE_WIDTH: 0.45
G1 F1576
G1 X160.95 Y153.698 E.05181
G1 X163.698 Y150.95 E.12363
G1 X160.95 Y150.95 E.08742
G1 X179.05 Y169.05 E.81442
G1 X179.05 Y166.302 E.08742
G1 X176.302 Y169.05 E.12363
G1 X171.374 Y169.05 E.15681
G1 X160.95 Y158.626 E.46902
G1 X160.95 Y161.374 E.08742
G1 X171.374 Y150.95 E.46902
G1 X168.626 Y150.95 E.08742
G1 X179.05 Y161.374 E.46902
G1 X179.05 Y158.626 E.08742
G1 X168.626 Y169.05 E.46903
G1 X163.698 Y169.05 E.15681
G1 X160.95 Y166.302 E.12363
G1 X160.95 Y169.05 E.08742
G1 X179.05 Y150.95 E.81442
G1 X176.302 Y150.95 E.08742
G1 X179.05 Y153.698 E.12363
G1 X179.05 Y155.326 E.05181
; CHANGE_LAYER
; Z_HEIGHT: 5.2
; LAYER_HEIGHT: 0.2
; WIPE_START
G1 F14739.13
G1 X179.05 Y154.326 E-.38
; WIPE_END
G1 E-.02 F1800
; layer num/total_layer_count: 26/100
; update layer progress
M73 L26
M991 S0 P25 ;notify layer change
G17
G3 Z5.4 I1.217 J0 P1  F60000
;========Date 20250611========
; SKIPPABLE_START
; SKIPTYPE: timelapse
M622.1 S1 ; for prev firware, default turned on

M1002 judge_flag timelapse_record_flag
M622 J1

M400

 ; timelapse without wipe tower
    M971 S11 C10 O0
    M1004 S5 P1  ; external shutter

M623

; SKIPPABLE_END

; OBJECT_ID: 15
G1 X179.398 Y169.398
G1 Z5.2
G1 E.4 F1800
; FEATURE: Inner wall
G1 F1574
G1 X160.602 Y169.398 E.59805
G1 X160.602 Y150.602 E.59805
G1 X179.398 Y150.602 E.59805
G1 X179.398 Y169.338 E.59614
M73 P60 R15
G1 X179.79 Y169.79 F60000
; FEATURE: Outer wall
; LINE_WIDTH: 0.42
G1 F1574
M204 S5000
G1 X160.21 Y169.79 E.57708
G1 X160.21 Y150.21 E.57708
G1 X179.79 Y150.21 E.57708
G1 X179.79 Y169.73 E.57531
; WIPE_START
G1 F12000
M204 S10000
G1 X178.79 Y169.733 E-.38
; WIPE_END
G1 E-.02 F1800
G17
G3 Z5.6 I1.217 J.022 P1  F60000
G1 X179.05 Y155.326 Z5.6
G1 Z5.2
G1 E.4 F1800
; FEATURE: Sparse infill
; LINE_WIDTH: 0.45
G1 F1574
G1 X179.05 Y153.698 E.05181
G1 X176.302 Y150.95 E.12363
G1 X179.05 Y150.95 E.08742
G1 X160.95 Y169.05 E.81442
G1 X160.95 Y166.302 E.08742
G1 X163.698 Y169.05 E.12363
G1 X168.626 Y169.05 E.15681
G1 X179.05 Y158.626 E.46903
G1 X179.05 Y161.374 E.08742
G1 X168.626 Y150.95 E.46902
G1 X171.374 Y150.95 E.08742
G1 X160.95 Y161.374 E.46902
G1 X160.95 Y158.626 E.08742
G1 X171.374 Y169.05 E.46902
G1 X176.302 Y169.05 E.15681
G1 X179.05 Y166.302 E.12363
G1 X179.05 Y169.05 E.08742
G1 X160.95 Y150.95 E.81442
G1 X163.698 Y150.95 E.08742
G1 X160.95 Y153.698 E.12363
G1 X160.95 Y155.326 E.05181
; CHANGE_LAYER
; Z_HEIGHT: 5.4
; LAYER_HEIGHT: 0.2
; WIPE_START
G1 F14739.13
G1 X160.95 Y154.326 E-.38
; WIPE_END
G1 E-.02 F1800
; layer num/total_layer_count: 27/100
; update layer progress
M73 L27
M991 S0 P26 ;notify layer change
G17
G3 Z5.6 I1.217 J0 P1  F60000
;========Date 20250611========
; SKIPPABLE_START
; SKIPTYPE: timelapse
M622.1 S1 ; for prev firware, default turned on

M1002 judge_flag timelapse_record_flag
M622 J1

M400

 ; timelapse without wipe tower
    M971 S11 C10 O0
    M1004 S5 P1  ; external shutter

M623

; SKIPPABLE_END

; OBJECT_ID: 15
G1 X179.398 Y169.398
G1 Z5.4
G1 E.4 F1800
; FEATURE: Inner wall
G1 F1576
G1 X160.602 Y169.398 E.59805
G1 X160.602 Y150.602 E.59805
G1 X179.398 Y150.602 E.59805
G1 X179.398 Y169.338 E.59614
G1 X179.79 Y169.79 F60000
; FEATURE: Outer wall
; LINE_WIDTH: 0.42
G1 F1576
M204 S5000
G1 X160.21 Y169.79 E.57708
G1 X160.21 Y150.21 E.57708
G1 X179.79 Y150.21 E.57708
G1 X179.79 Y169.73 E.57531
; WIPE_START
G1 F12000
M204 S10000
G1 X178.79 Y169.733 E-.38
; WIPE_END
G1 E-.02 F1800
G17
G3 Z5.8 I.765 J-.947 P1  F60000
G1 X160.95 Y155.326 Z5.8
G1 Z5.4
G1 E.4 F1800
; FEATURE: Sparse infill
; LINE_WIDTH: 0.45
G1 F1576
G1 X160.95 Y153.698 E.05181
G1 X163.698 Y150.95 E.12363
G1 X160.95 Y150.95 E.08742
G1 X179.05 Y169.05 E.81442
G1 X179.05 Y166.302 E.08742
G1 X176.302 Y169.05 E.12363
G1 X171.374 Y169.05 E.15681
G1 X160.95 Y158.626 E.46902
G1 X160.95 Y161.374 E.08742
G1 X171.374 Y150.95 E.46902
G1 X168.626 Y150.95 E.08742
G1 X179.05 Y161.374 E.46902
G1 X179.05 Y158.626 E.08742
G1 X168.626 Y169.05 E.46903
G1 X163.698 Y169.05 E.15681
G1 X160.95 Y166.302 E.12363
G1 X160.95 Y169.05 E.08742
G1 X179.05 Y150.95 E.81442
G1 X176.302 Y150.95 E.08742
G1 X179.05 Y153.698 E.12363
G1 X179.05 Y155.326 E.05181
; CHANGE_LAYER
; Z_HEIGHT: 5.6
; LAYER_HEIGHT: 0.2
; WIPE_START
M73 P61 R15
G1 F14739.13
G1 X179.05 Y154.326 E-.38
; WIPE_END
G1 E-.02 F1800
; layer num/total_layer_count: 28/100
; update layer progress
M73 L28
M991 S0 P27 ;notify layer change
G17
G3 Z5.8 I1.217 J0 P1  F60000
;========Date 20250611========
; SKIPPABLE_START
; SKIPTYPE: timelapse
M622.1 S1 ; for prev firware, default turned on

M1002 judge_flag timelapse_record_flag
M622 J1

M400

 ; timelapse without wipe tower
    M971 S11 C10 O0
    M1004 S5 P1  ; external shutter

M623

; SKIPPABLE_END

; OBJECT_ID: 15
G1 X179.398 Y169.398
G1 Z5.6
G1 E.4 F1800
; FEATURE: Inner wall
G1 F1574
G1 X160.602 Y169.398 E.59805
G1 X160.602 Y150.602 E.59805
G1 X179.398 Y150.602 E.59805
G1 X179.398 Y169.338 E.59614
G1 X179.79 Y169.79 F60000
; FEATURE: Outer wall
; LINE_WIDTH: 0.42
G1 F1574
M204 S5000
G1 X160.21 Y169.79 E.57708
G1 X160.21 Y150.21 E.57708
G1 X179.79 Y150.21 E.57708
G1 X179.79 Y169.73 E.57531
; WIPE_START
G1 F12000
M204 S10000
G1 X178.79 Y169.733 E-.38
; WIPE_END
G1 E-.02 F1800
G17
G3 Z6 I1.217 J.022 P1  F60000
G1 X179.05 Y155.326 Z6
G1 Z5.6
G1 E.4 F1800
; FEATURE: Sparse infill
; LINE_WIDTH: 0.45
G1 F1574
G1 X179.05 Y153.698 E.05181
G1 X176.302 Y150.95 E.12363
G1 X179.05 Y150.95 E.08742
G1 X160.95 Y169.05 E.81442
G1 X160.95 Y166.302 E.08742
G1 X163.698 Y169.05 E.12363
G1 X168.626 Y169.05 E.15681
G1 X179.05 Y158.626 E.46903
G1 X179.05 Y161.374 E.08742
G1 X168.626 Y150.95 E.46902
G1 X171.374 Y150.95 E.08742
G1 X160.95 Y161.374 E.46902
G1 X160.95 Y158.626 E.08742
G1 X171.374 Y169.05 E.46902
G1 X176.302 Y169.05 E.15681
G1 X179.05 Y166.302 E.12363
G1 X179.05 Y169.05 E.08742
G1 X160.95 Y150.95 E.81442
G1 X163.698 Y150.95 E.08742
G1 X160.95 Y153.698 E.12363
G1 X160.95 Y155.326 E.05181
; CHANGE_LAYER
; Z_HEIGHT: 5.8
; LAYER_HEIGHT: 0.2
; WIPE_START
G1 F14739.13
G1 X160.95 Y154.326 E-.38
; WIPE_END
G1 E-.02 F1800
; layer num/total_layer_count: 29/100
; update layer progress
M73 L29
M991 S0 P28 ;notify layer change
G17
G3 Z6 I1.217 J0 P1  F60000
;========Date 20250611========
; SKIPPABLE_START
; SKIPTYPE: timelapse
M622.1 S1 ; for prev firware, default turned on

M1002 judge_flag timelapse_record_flag
M622 J1

M400

 ; timelapse without wipe tower
    M971 S11 C10 O0
    M1004 S5 P1  ; external shutter

M623

; SKIPPABLE_END

; OBJECT_ID: 15
G1 X179.398 Y169.398
G1 Z5.8
G1 E.4 F1800
; FEATURE: Inner wall
G1 F1576
G1 X160.602 Y169.398 E.59805
G1 X160.602 Y150.602 E.59805
G1 X179.398 Y150.602 E.59805
G1 X179.398 Y169.338 E.59614
G1 X179.79 Y169.79 F60000
; FEATURE: Outer wall
; LINE_WIDTH: 0.42
G1 F1576
M204 S5000
G1 X160.21 Y169.79 E.57708
G1 X160.21 Y150.21 E.57708
G1 X179.79 Y150.21 E.57708
G1 X179.79 Y169.73 E.57531
; WIPE_START
G1 F12000
M204 S10000
G1 X178.79 Y169.733 E-.38
; WIPE_END
G1 E-.02 F1800
G17
G3 Z6.2 I.765 J-.947 P1  F60000
G1 X160.95 Y155.326 Z6.2
G1 Z5.8
G1 E.4 F1800
; FEATURE: Sparse infill
; LINE_WIDTH: 0.45
G1 F1576
G1 X160.95 Y153.698 E.05181
G1 X163.698 Y150.95 E.12363
G1 X160.95 Y150.95 E.08742
G1 X179.05 Y169.05 E.81442
G1 X179.05 Y166.302 E.08742
G1 X176.302 Y169.05 E.12363
G1 X171.374 Y169.05 E.15681
G1 X160.95 Y158.626 E.46902
G1 X160.95 Y161.374 E.08742
G1 X171.374 Y150.95 E.46902
G1 X168.626 Y150.95 E.08742
G1 X179.05 Y161.374 E.46902
G1 X179.05 Y158.626 E.08742
G1 X168.626 Y169.05 E.46903
G1 X163.698 Y169.05 E.15681
G1 X160.95 Y166.302 E.12363
G1 X160.95 Y169.05 E.08742
G1 X179.05 Y150.95 E.81442
G1 X176.302 Y150.95 E.08742
M73 P62 R15
G1 X179.05 Y153.698 E.12363
G1 X179.05 Y155.326 E.05181
; CHANGE_LAYER
; Z_HEIGHT: 6
; LAYER_HEIGHT: 0.2
; WIPE_START
G1 F14739.13
M73 P62 R14
G1 X179.05 Y154.326 E-.38
; WIPE_END
G1 E-.02 F1800
; layer num/total_layer_count: 30/100
; update layer progress
M73 L30
M991 S0 P29 ;notify layer change
G17
G3 Z6.2 I1.217 J0 P1  F60000
;========Date 20250611========
; SKIPPABLE_START
; SKIPTYPE: timelapse
M622.1 S1 ; for prev firware, default turned on

M1002 judge_flag timelapse_record_flag
M622 J1

M400

 ; timelapse without wipe tower
    M971 S11 C10 O0
    M1004 S5 P1  ; external shutter

M623

; SKIPPABLE_END

; OBJECT_ID: 15
G1 X179.398 Y169.398
G1 Z6
G1 E.4 F1800
; FEATURE: Inner wall
G1 F1574
G1 X160.602 Y169.398 E.59805
G1 X160.602 Y150.602 E.59805
G1 X179.398 Y150.602 E.59805
G1 X179.398 Y169.338 E.59614
G1 X179.79 Y169.79 F60000
; FEATURE: Outer wall
; LINE_WIDTH: 0.42
G1 F1574
M204 S5000
G1 X160.21 Y169.79 E.57708
G1 X160.21 Y150.21 E.57708
G1 X179.79 Y150.21 E.57708
G1 X179.79 Y169.73 E.57531
; WIPE_START
G1 F12000
M204 S10000
G1 X178.79 Y169.733 E-.38
; WIPE_END
G1 E-.02 F1800
G17
G3 Z6.4 I1.217 J.022 P1  F60000
G1 X179.05 Y155.326 Z6.4
G1 Z6
G1 E.4 F1800
; FEATURE: Sparse infill
; LINE_WIDTH: 0.45
G1 F1574
G1 X179.05 Y153.698 E.05181
G1 X176.302 Y150.95 E.12363
G1 X179.05 Y150.95 E.08742
G1 X160.95 Y169.05 E.81442
G1 X160.95 Y166.302 E.08742
G1 X163.698 Y169.05 E.12363
G1 X168.626 Y169.05 E.15681
G1 X179.05 Y158.626 E.46903
G1 X179.05 Y161.374 E.08742
G1 X168.626 Y150.95 E.46902
G1 X171.374 Y150.95 E.08742
G1 X160.95 Y161.374 E.46902
G1 X160.95 Y158.626 E.08742
G1 X171.374 Y169.05 E.46902
G1 X176.302 Y169.05 E.15681
G1 X179.05 Y166.302 E.12363
G1 X179.05 Y169.05 E.08742
G1 X160.95 Y150.95 E.81442
G1 X163.698 Y150.95 E.08742
G1 X160.95 Y153.698 E.12363
G1 X160.95 Y155.326 E.05181
; CHANGE_LAYER
; Z_HEIGHT: 6.2
; LAYER_HEIGHT: 0.2
; WIPE_START
G1 F14739.13
G1 X160.95 Y154.326 E-.38
; WIPE_END
G1 E-.02 F1800
; layer num/total_layer_count: 31/100
; update layer progress
M73 L31
M991 S0 P30 ;notify layer change
G17
G3 Z6.4 I1.217 J0 P1  F60000
;========Date 20250611========
; SKIPPABLE_START
; SKIPTYPE: timelapse
M622.1 S1 ; for prev firware, default turned on

M1002 judge_flag timelapse_record_flag
M622 J1

M400

 ; timelapse without wipe tower
    M971 S11 C10 O0
    M1004 S5 P1  ; external shutter

M623

; SKIPPABLE_END

; OBJECT_ID: 15
G1 X179.398 Y169.398
G1 Z6.2
G1 E.4 F1800
; FEATURE: Inner wall
G1 F1576
G1 X160.602 Y169.398 E.59805
G1 X160.602 Y150.602 E.59805
G1 X179.398 Y150.602 E.59805
G1 X179.398 Y169.338 E.59614
G1 X179.79 Y169.79 F60000
; FEATURE: Outer wall
; LINE_WIDTH: 0.42
G1 F1576
M204 S5000
G1 X160.21 Y169.79 E.57708
G1 X160.21 Y150.21 E.57708
G1 X179.79 Y150.21 E.57708
G1 X179.79 Y169.73 E.57531
; WIPE_START
G1 F12000
M204 S10000
G1 X178.79 Y169.733 E-.38
; WIPE_END
G1 E-.02 F1800
G17
G3 Z6.6 I.765 J-.947 P1  F60000
G1 X160.95 Y155.326 Z6.6
G1 Z6.2
G1 E.4 F1800
; FEATURE: Sparse infill
; LINE_WIDTH: 0.45
G1 F1576
G1 X160.95 Y153.698 E.05181
G1 X163.698 Y150.95 E.12363
G1 X160.95 Y150.95 E.08742
G1 X179.05 Y169.05 E.81442
G1 X179.05 Y166.302 E.08742
G1 X176.302 Y169.05 E.12363
G1 X171.374 Y169.05 E.15681
G1 X160.95 Y158.626 E.46902
G1 X160.95 Y161.374 E.08742
G1 X171.374 Y150.95 E.46902
G1 X168.626 Y150.95 E.08742
G1 X179.05 Y161.374 E.46902
G1 X179.05 Y158.626 E.08742
G1 X168.626 Y169.05 E.46903
G1 X163.698 Y169.05 E.15681
M73 P63 R14
G1 X160.95 Y166.302 E.12363
G1 X160.95 Y169.05 E.08742
G1 X179.05 Y150.95 E.81442
G1 X176.302 Y150.95 E.08742
G1 X179.05 Y153.698 E.12363
G1 X179.05 Y155.326 E.05181
; CHANGE_LAYER
; Z_HEIGHT: 6.4
; LAYER_HEIGHT: 0.2
; WIPE_START
G1 F14739.13
G1 X179.05 Y154.326 E-.38
; WIPE_END
G1 E-.02 F1800
; layer num/total_layer_count: 32/100
; update layer progress
M73 L32
M991 S0 P31 ;notify layer change
G17
G3 Z6.6 I1.217 J0 P1  F60000
;========Date 20250611========
; SKIPPABLE_START
; SKIPTYPE: timelapse
M622.1 S1 ; for prev firware, default turned on

M1002 judge_flag timelapse_record_flag
M622 J1

M400

 ; timelapse without wipe tower
    M971 S11 C10 O0
    M1004 S5 P1  ; external shutter

M623

; SKIPPABLE_END

; OBJECT_ID: 15
G1 X179.398 Y169.398
G1 Z6.4
G1 E.4 F1800
; FEATURE: Inner wall
G1 F1574
G1 X160.602 Y169.398 E.59805
G1 X160.602 Y150.602 E.59805
G1 X179.398 Y150.602 E.59805
G1 X179.398 Y169.338 E.59614
G1 X179.79 Y169.79 F60000
; FEATURE: Outer wall
; LINE_WIDTH: 0.42
G1 F1574
M204 S5000
G1 X160.21 Y169.79 E.57708
G1 X160.21 Y150.21 E.57708
G1 X179.79 Y150.21 E.57708
G1 X179.79 Y169.73 E.57531
; WIPE_START
G1 F12000
M204 S10000
G1 X178.79 Y169.733 E-.38
; WIPE_END
G1 E-.02 F1800
G17
G3 Z6.8 I1.217 J.022 P1  F60000
G1 X179.05 Y155.326 Z6.8
G1 Z6.4
G1 E.4 F1800
; FEATURE: Sparse infill
; LINE_WIDTH: 0.45
G1 F1574
G1 X179.05 Y153.698 E.05181
G1 X176.302 Y150.95 E.12363
G1 X179.05 Y150.95 E.08742
G1 X160.95 Y169.05 E.81442
G1 X160.95 Y166.302 E.08742
G1 X163.698 Y169.05 E.12363
G1 X168.626 Y169.05 E.15681
G1 X179.05 Y158.626 E.46903
G1 X179.05 Y161.374 E.08742
G1 X168.626 Y150.95 E.46902
G1 X171.374 Y150.95 E.08742
G1 X160.95 Y161.374 E.46902
G1 X160.95 Y158.626 E.08742
G1 X171.374 Y169.05 E.46902
G1 X176.302 Y169.05 E.15681
G1 X179.05 Y166.302 E.12363
G1 X179.05 Y169.05 E.08742
G1 X160.95 Y150.95 E.81442
G1 X163.698 Y150.95 E.08742
G1 X160.95 Y153.698 E.12363
G1 X160.95 Y155.326 E.05181
; CHANGE_LAYER
; Z_HEIGHT: 6.6
; LAYER_HEIGHT: 0.2
; WIPE_START
G1 F14739.13
G1 X160.95 Y154.326 E-.38
; WIPE_END
G1 E-.02 F1800
; layer num/total_layer_count: 33/100
; update layer progress
M73 L33
M991 S0 P32 ;notify layer change
G17
G3 Z6.8 I1.217 J0 P1  F60000
;========Date 20250611========
; SKIPPABLE_START
; SKIPTYPE: timelapse
M622.1 S1 ; for prev firware, default turned on

M1002 judge_flag timelapse_record_flag
M622 J1

M400

 ; timelapse without wipe tower
    M971 S11 C10 O0
    M1004 S5 P1  ; external shutter

M623

; SKIPPABLE_END

; OBJECT_ID: 15
G1 X179.398 Y169.398
G1 Z6.6
G1 E.4 F1800
; FEATURE: Inner wall
G1 F1576
G1 X160.602 Y169.398 E.59805
G1 X160.602 Y150.602 E.59805
G1 X179.398 Y150.602 E.59805
G1 X179.398 Y169.338 E.59614
G1 X179.79 Y169.79 F60000
; FEATURE: Outer wall
; LINE_WIDTH: 0.42
G1 F1576
M204 S5000
G1 X160.21 Y169.79 E.57708
G1 X160.21 Y150.21 E.57708
G1 X179.79 Y150.21 E.57708
G1 X179.79 Y169.73 E.57531
; WIPE_START
G1 F12000
M204 S10000
G1 X178.79 Y169.733 E-.38
; WIPE_END
G1 E-.02 F1800
G17
G3 Z7 I.765 J-.947 P1  F60000
G1 X160.95 Y155.326 Z7
G1 Z6.6
G1 E.4 F1800
; FEATURE: Sparse infill
; LINE_WIDTH: 0.45
G1 F1576
G1 X160.95 Y153.698 E.05181
G1 X163.698 Y150.95 E.12363
G1 X160.95 Y150.95 E.08742
G1 X179.05 Y169.05 E.81442
G1 X179.05 Y166.302 E.08742
G1 X176.302 Y169.05 E.12363
G1 X171.374 Y169.05 E.15681
G1 X160.95 Y158.626 E.46902
G1 X160.95 Y161.374 E.08742
G1 X171.374 Y150.95 E.46902
G1 X168.626 Y150.95 E.08742
G1 X179.05 Y161.374 E.46902
G1 X179.05 Y158.626 E.08742
M73 P64 R14
G1 X168.626 Y169.05 E.46903
G1 X163.698 Y169.05 E.15681
G1 X160.95 Y166.302 E.12363
G1 X160.95 Y169.05 E.08742
G1 X179.05 Y150.95 E.81442
G1 X176.302 Y150.95 E.08742
G1 X179.05 Y153.698 E.12363
G1 X179.05 Y155.326 E.05181
; CHANGE_LAYER
; Z_HEIGHT: 6.8
; LAYER_HEIGHT: 0.2
; WIPE_START
G1 F14739.13
G1 X179.05 Y154.326 E-.38
; WIPE_END
G1 E-.02 F1800
; layer num/total_layer_count: 34/100
; update layer progress
M73 L34
M991 S0 P33 ;notify layer change
G17
G3 Z7 I1.217 J0 P1  F60000
;========Date 20250611========
; SKIPPABLE_START
; SKIPTYPE: timelapse
M622.1 S1 ; for prev firware, default turned on

M1002 judge_flag timelapse_record_flag
M622 J1

M400

 ; timelapse without wipe tower
    M971 S11 C10 O0
    M1004 S5 P1  ; external shutter

M623

; SKIPPABLE_END

; OBJECT_ID: 15
G1 X179.398 Y169.398
G1 Z6.8
G1 E.4 F1800
; FEATURE: Inner wall
G1 F1574
G1 X160.602 Y169.398 E.59805
G1 X160.602 Y150.602 E.59805
G1 X179.398 Y150.602 E.59805
G1 X179.398 Y169.338 E.59614
G1 X179.79 Y169.79 F60000
; FEATURE: Outer wall
; LINE_WIDTH: 0.42
G1 F1574
M204 S5000
G1 X160.21 Y169.79 E.57708
G1 X160.21 Y150.21 E.57708
G1 X179.79 Y150.21 E.57708
G1 X179.79 Y169.73 E.57531
; WIPE_START
G1 F12000
M204 S10000
G1 X178.79 Y169.733 E-.38
; WIPE_END
G1 E-.02 F1800
G17
G3 Z7.2 I1.217 J.022 P1  F60000
G1 X179.05 Y155.326 Z7.2
G1 Z6.8
G1 E.4 F1800
; FEATURE: Sparse infill
; LINE_WIDTH: 0.45
G1 F1574
G1 X179.05 Y153.698 E.05181
G1 X176.302 Y150.95 E.12363
G1 X179.05 Y150.95 E.08742
G1 X160.95 Y169.05 E.81442
G1 X160.95 Y166.302 E.08742
G1 X163.698 Y169.05 E.12363
G1 X168.626 Y169.05 E.15681
G1 X179.05 Y158.626 E.46903
G1 X179.05 Y161.374 E.08742
G1 X168.626 Y150.95 E.46902
G1 X171.374 Y150.95 E.08742
G1 X160.95 Y161.374 E.46902
G1 X160.95 Y158.626 E.08742
G1 X171.374 Y169.05 E.46902
G1 X176.302 Y169.05 E.15681
G1 X179.05 Y166.302 E.12363
G1 X179.05 Y169.05 E.08742
M73 P64 R13
G1 X160.95 Y150.95 E.81442
G1 X163.698 Y150.95 E.08742
G1 X160.95 Y153.698 E.12363
G1 X160.95 Y155.326 E.05181
; CHANGE_LAYER
; Z_HEIGHT: 7
; LAYER_HEIGHT: 0.2
; WIPE_START
G1 F14739.13
G1 X160.95 Y154.326 E-.38
; WIPE_END
G1 E-.02 F1800
; layer num/total_layer_count: 35/100
; update layer progress
M73 L35
M991 S0 P34 ;notify layer change
G17
G3 Z7.2 I1.217 J0 P1  F60000
;========Date 20250611========
; SKIPPABLE_START
; SKIPTYPE: timelapse
M622.1 S1 ; for prev firware, default turned on

M1002 judge_flag timelapse_record_flag
M622 J1

M400

 ; timelapse without wipe tower
    M971 S11 C10 O0
    M1004 S5 P1  ; external shutter

M623

; SKIPPABLE_END

; OBJECT_ID: 15
G1 X179.398 Y169.398
G1 Z7
G1 E.4 F1800
; FEATURE: Inner wall
G1 F1576
G1 X160.602 Y169.398 E.59805
G1 X160.602 Y150.602 E.59805
G1 X179.398 Y150.602 E.59805
G1 X179.398 Y169.338 E.59614
G1 X179.79 Y169.79 F60000
; FEATURE: Outer wall
; LINE_WIDTH: 0.42
G1 F1576
M204 S5000
G1 X160.21 Y169.79 E.57708
G1 X160.21 Y150.21 E.57708
G1 X179.79 Y150.21 E.57708
G1 X179.79 Y169.73 E.57531
; WIPE_START
G1 F12000
M204 S10000
G1 X178.79 Y169.733 E-.38
; WIPE_END
G1 E-.02 F1800
G17
G3 Z7.4 I.765 J-.947 P1  F60000
G1 X160.95 Y155.326 Z7.4
G1 Z7
G1 E.4 F1800
; FEATURE: Sparse infill
; LINE_WIDTH: 0.45
G1 F1576
G1 X160.95 Y153.698 E.05181
G1 X163.698 Y150.95 E.12363
G1 X160.95 Y150.95 E.08742
G1 X179.05 Y169.05 E.81442
G1 X179.05 Y166.302 E.08742
G1 X176.302 Y169.05 E.12363
G1 X171.374 Y169.05 E.15681
G1 X160.95 Y158.626 E.46902
G1 X160.95 Y161.374 E.08742
M73 P65 R13
G1 X171.374 Y150.95 E.46902
G1 X168.626 Y150.95 E.08742
G1 X179.05 Y161.374 E.46902
G1 X179.05 Y158.626 E.08742
G1 X168.626 Y169.05 E.46903
G1 X163.698 Y169.05 E.15681
G1 X160.95 Y166.302 E.12363
G1 X160.95 Y169.05 E.08742
G1 X179.05 Y150.95 E.81442
G1 X176.302 Y150.95 E.08742
G1 X179.05 Y153.698 E.12363
G1 X179.05 Y155.326 E.05181
; CHANGE_LAYER
; Z_HEIGHT: 7.2
; LAYER_HEIGHT: 0.2
; WIPE_START
G1 F14739.13
G1 X179.05 Y154.326 E-.38
; WIPE_END
G1 E-.02 F1800
; layer num/total_layer_count: 36/100
; update layer progress
M73 L36
M991 S0 P35 ;notify layer change
G17
G3 Z7.4 I1.217 J0 P1  F60000
;========Date 20250611========
; SKIPPABLE_START
; SKIPTYPE: timelapse
M622.1 S1 ; for prev firware, default turned on

M1002 judge_flag timelapse_record_flag
M622 J1

M400

 ; timelapse without wipe tower
    M971 S11 C10 O0
    M1004 S5 P1  ; external shutter

M623

; SKIPPABLE_END

; OBJECT_ID: 15
G1 X179.398 Y169.398
G1 Z7.2
G1 E.4 F1800
; FEATURE: Inner wall
G1 F1574
G1 X160.602 Y169.398 E.59805
G1 X160.602 Y150.602 E.59805
G1 X179.398 Y150.602 E.59805
G1 X179.398 Y169.338 E.59614
G1 X179.79 Y169.79 F60000
; FEATURE: Outer wall
; LINE_WIDTH: 0.42
G1 F1574
M204 S5000
G1 X160.21 Y169.79 E.57708
G1 X160.21 Y150.21 E.57708
G1 X179.79 Y150.21 E.57708
G1 X179.79 Y169.73 E.57531
; WIPE_START
G1 F12000
M204 S10000
G1 X178.79 Y169.733 E-.38
; WIPE_END
G1 E-.02 F1800
G17
G3 Z7.6 I1.217 J.022 P1  F60000
G1 X179.05 Y155.326 Z7.6
G1 Z7.2
G1 E.4 F1800
; FEATURE: Sparse infill
; LINE_WIDTH: 0.45
G1 F1574
G1 X179.05 Y153.698 E.05181
G1 X176.302 Y150.95 E.12363
G1 X179.05 Y150.95 E.08742
G1 X160.95 Y169.05 E.81442
G1 X160.95 Y166.302 E.08742
G1 X163.698 Y169.05 E.12363
G1 X168.626 Y169.05 E.15681
G1 X179.05 Y158.626 E.46903
G1 X179.05 Y161.374 E.08742
G1 X168.626 Y150.95 E.46902
G1 X171.374 Y150.95 E.08742
G1 X160.95 Y161.374 E.46902
G1 X160.95 Y158.626 E.08742
G1 X171.374 Y169.05 E.46902
G1 X176.302 Y169.05 E.15681
G1 X179.05 Y166.302 E.12363
G1 X179.05 Y169.05 E.08742
G1 X160.95 Y150.95 E.81442
G1 X163.698 Y150.95 E.08742
G1 X160.95 Y153.698 E.12363
G1 X160.95 Y155.326 E.05181
; CHANGE_LAYER
; Z_HEIGHT: 7.4
; LAYER_HEIGHT: 0.2
; WIPE_START
G1 F14739.13
G1 X160.95 Y154.326 E-.38
; WIPE_END
G1 E-.02 F1800
; layer num/total_layer_count: 37/100
; update layer progress
M73 L37
M991 S0 P36 ;notify layer change
G17
G3 Z7.6 I1.217 J0 P1  F60000
;========Date 20250611========
; SKIPPABLE_START
; SKIPTYPE: timelapse
M622.1 S1 ; for prev firware, default turned on

M1002 judge_flag timelapse_record_flag
M622 J1

M400

 ; timelapse without wipe tower
    M971 S11 C10 O0
    M1004 S5 P1  ; external shutter

M623

; SKIPPABLE_END

; OBJECT_ID: 15
G1 X179.398 Y169.398
G1 Z7.4
G1 E.4 F1800
; FEATURE: Inner wall
G1 F1576
G1 X160.602 Y169.398 E.59805
G1 X160.602 Y150.602 E.59805
G1 X179.398 Y150.602 E.59805
G1 X179.398 Y169.338 E.59614
G1 X179.79 Y169.79 F60000
; FEATURE: Outer wall
; LINE_WIDTH: 0.42
G1 F1576
M204 S5000
G1 X160.21 Y169.79 E.57708
G1 X160.21 Y150.21 E.57708
G1 X179.79 Y150.21 E.57708
G1 X179.79 Y169.73 E.57531
; WIPE_START
G1 F12000
M204 S10000
G1 X178.79 Y169.733 E-.38
; WIPE_END
G1 E-.02 F1800
G17
G3 Z7.8 I.765 J-.947 P1  F60000
G1 X160.95 Y155.326 Z7.8
G1 Z7.4
G1 E.4 F1800
; FEATURE: Sparse infill
; LINE_WIDTH: 0.45
G1 F1576
G1 X160.95 Y153.698 E.05181
G1 X163.698 Y150.95 E.12363
G1 X160.95 Y150.95 E.08742
G1 X179.05 Y169.05 E.81442
G1 X179.05 Y166.302 E.08742
G1 X176.302 Y169.05 E.12363
G1 X171.374 Y169.05 E.15681
M73 P66 R13
G1 X160.95 Y158.626 E.46902
G1 X160.95 Y161.374 E.08742
G1 X171.374 Y150.95 E.46902
G1 X168.626 Y150.95 E.08742
G1 X179.05 Y161.374 E.46902
G1 X179.05 Y158.626 E.08742
G1 X168.626 Y169.05 E.46903
G1 X163.698 Y169.05 E.15681
G1 X160.95 Y166.302 E.12363
G1 X160.95 Y169.05 E.08742
G1 X179.05 Y150.95 E.81442
G1 X176.302 Y150.95 E.08742
G1 X179.05 Y153.698 E.12363
G1 X179.05 Y155.326 E.05181
; CHANGE_LAYER
; Z_HEIGHT: 7.6
; LAYER_HEIGHT: 0.2
; WIPE_START
G1 F14739.13
G1 X179.05 Y154.326 E-.38
; WIPE_END
G1 E-.02 F1800
; layer num/total_layer_count: 38/100
; update layer progress
M73 L38
M991 S0 P37 ;notify layer change
G17
G3 Z7.8 I1.217 J0 P1  F60000
;========Date 20250611========
; SKIPPABLE_START
; SKIPTYPE: timelapse
M622.1 S1 ; for prev firware, default turned on

M1002 judge_flag timelapse_record_flag
M622 J1

M400

 ; timelapse without wipe tower
    M971 S11 C10 O0
    M1004 S5 P1  ; external shutter

M623

; SKIPPABLE_END

; OBJECT_ID: 15
G1 X179.398 Y169.398
G1 Z7.6
G1 E.4 F1800
; FEATURE: Inner wall
G1 F1574
G1 X160.602 Y169.398 E.59805
G1 X160.602 Y150.602 E.59805
G1 X179.398 Y150.602 E.59805
G1 X179.398 Y169.338 E.59614
G1 X179.79 Y169.79 F60000
; FEATURE: Outer wall
; LINE_WIDTH: 0.42
G1 F1574
M204 S5000
G1 X160.21 Y169.79 E.57708
G1 X160.21 Y150.21 E.57708
G1 X179.79 Y150.21 E.57708
G1 X179.79 Y169.73 E.57531
; WIPE_START
G1 F12000
M204 S10000
G1 X178.79 Y169.733 E-.38
; WIPE_END
G1 E-.02 F1800
G17
G3 Z8 I1.217 J.022 P1  F60000
G1 X179.05 Y155.326 Z8
G1 Z7.6
G1 E.4 F1800
; FEATURE: Sparse infill
; LINE_WIDTH: 0.45
G1 F1574
G1 X179.05 Y153.698 E.05181
G1 X176.302 Y150.95 E.12363
G1 X179.05 Y150.95 E.08742
G1 X160.95 Y169.05 E.81442
G1 X160.95 Y166.302 E.08742
G1 X163.698 Y169.05 E.12363
G1 X168.626 Y169.05 E.15681
G1 X179.05 Y158.626 E.46903
G1 X179.05 Y161.374 E.08742
G1 X168.626 Y150.95 E.46902
G1 X171.374 Y150.95 E.08742
G1 X160.95 Y161.374 E.46902
G1 X160.95 Y158.626 E.08742
G1 X171.374 Y169.05 E.46902
G1 X176.302 Y169.05 E.15681
G1 X179.05 Y166.302 E.12363
G1 X179.05 Y169.05 E.08742
G1 X160.95 Y150.95 E.81442
G1 X163.698 Y150.95 E.08742
G1 X160.95 Y153.698 E.12363
G1 X160.95 Y155.326 E.05181
; CHANGE_LAYER
; Z_HEIGHT: 7.8
; LAYER_HEIGHT: 0.2
; WIPE_START
G1 F14739.13
G1 X160.95 Y154.326 E-.38
; WIPE_END
G1 E-.02 F1800
; layer num/total_layer_count: 39/100
; update layer progress
M73 L39
M991 S0 P38 ;notify layer change
G17
G3 Z8 I1.217 J0 P1  F60000
;========Date 20250611========
; SKIPPABLE_START
; SKIPTYPE: timelapse
M622.1 S1 ; for prev firware, default turned on

M1002 judge_flag timelapse_record_flag
M622 J1

M400

 ; timelapse without wipe tower
    M971 S11 C10 O0
    M1004 S5 P1  ; external shutter

M623

; SKIPPABLE_END

; OBJECT_ID: 15
G1 X179.398 Y169.398
G1 Z7.8
G1 E.4 F1800
; FEATURE: Inner wall
G1 F1576
G1 X160.602 Y169.398 E.59805
G1 X160.602 Y150.602 E.59805
G1 X179.398 Y150.602 E.59805
G1 X179.398 Y169.338 E.59614
G1 X179.79 Y169.79 F60000
; FEATURE: Outer wall
; LINE_WIDTH: 0.42
G1 F1576
M204 S5000
G1 X160.21 Y169.79 E.57708
G1 X160.21 Y150.21 E.57708
G1 X179.79 Y150.21 E.57708
G1 X179.79 Y169.73 E.57531
; WIPE_START
G1 F12000
M204 S10000
G1 X178.79 Y169.733 E-.38
; WIPE_END
G1 E-.02 F1800
G17
M73 P67 R13
G3 Z8.2 I.765 J-.947 P1  F60000
G1 X160.95 Y155.326 Z8.2
G1 Z7.8
G1 E.4 F1800
; FEATURE: Sparse infill
; LINE_WIDTH: 0.45
G1 F1576
G1 X160.95 Y153.698 E.05181
G1 X163.698 Y150.95 E.12363
G1 X160.95 Y150.95 E.08742
G1 X179.05 Y169.05 E.81442
G1 X179.05 Y166.302 E.08742
G1 X176.302 Y169.05 E.12363
G1 X171.374 Y169.05 E.15681
G1 X160.95 Y158.626 E.46902
G1 X160.95 Y161.374 E.08742
G1 X171.374 Y150.95 E.46902
G1 X168.626 Y150.95 E.08742
M73 P67 R12
G1 X179.05 Y161.374 E.46902
G1 X179.05 Y158.626 E.08742
G1 X168.626 Y169.05 E.46903
G1 X163.698 Y169.05 E.15681
G1 X160.95 Y166.302 E.12363
G1 X160.95 Y169.05 E.08742
G1 X179.05 Y150.95 E.81442
G1 X176.302 Y150.95 E.08742
G1 X179.05 Y153.698 E.12363
G1 X179.05 Y155.326 E.05181
; CHANGE_LAYER
; Z_HEIGHT: 8
; LAYER_HEIGHT: 0.2
; WIPE_START
G1 F14739.13
G1 X179.05 Y154.326 E-.38
; WIPE_END
G1 E-.02 F1800
; layer num/total_layer_count: 40/100
; update layer progress
M73 L40
M991 S0 P39 ;notify layer change
G17
G3 Z8.2 I1.217 J0 P1  F60000
;========Date 20250611========
; SKIPPABLE_START
; SKIPTYPE: timelapse
M622.1 S1 ; for prev firware, default turned on

M1002 judge_flag timelapse_record_flag
M622 J1

M400

 ; timelapse without wipe tower
    M971 S11 C10 O0
    M1004 S5 P1  ; external shutter

M623

; SKIPPABLE_END

; OBJECT_ID: 15
G1 X179.398 Y169.398
G1 Z8
G1 E.4 F1800
; FEATURE: Inner wall
G1 F1574
G1 X160.602 Y169.398 E.59805
G1 X160.602 Y150.602 E.59805
G1 X179.398 Y150.602 E.59805
G1 X179.398 Y169.338 E.59614
G1 X179.79 Y169.79 F60000
; FEATURE: Outer wall
; LINE_WIDTH: 0.42
G1 F1574
M204 S5000
G1 X160.21 Y169.79 E.57708
G1 X160.21 Y150.21 E.57708
G1 X179.79 Y150.21 E.57708
G1 X179.79 Y169.73 E.57531
; WIPE_START
G1 F12000
M204 S10000
G1 X178.79 Y169.733 E-.38
; WIPE_END
G1 E-.02 F1800
G17
G3 Z8.4 I1.217 J.022 P1  F60000
G1 X179.05 Y155.326 Z8.4
G1 Z8
G1 E.4 F1800
; FEATURE: Sparse infill
; LINE_WIDTH: 0.45
G1 F1574
G1 X179.05 Y153.698 E.05181
G1 X176.302 Y150.95 E.12363
G1 X179.05 Y150.95 E.08742
G1 X160.95 Y169.05 E.81442
G1 X160.95 Y166.302 E.08742
G1 X163.698 Y169.05 E.12363
G1 X168.626 Y169.05 E.15681
G1 X179.05 Y158.626 E.46903
G1 X179.05 Y161.374 E.08742
G1 X168.626 Y150.95 E.46902
G1 X171.374 Y150.95 E.08742
G1 X160.95 Y161.374 E.46902
G1 X160.95 Y158.626 E.08742
G1 X171.374 Y169.05 E.46902
G1 X176.302 Y169.05 E.15681
G1 X179.05 Y166.302 E.12363
G1 X179.05 Y169.05 E.08742
G1 X160.95 Y150.95 E.81442
G1 X163.698 Y150.95 E.08742
G1 X160.95 Y153.698 E.12363
G1 X160.95 Y155.326 E.05181
; CHANGE_LAYER
; Z_HEIGHT: 8.2
; LAYER_HEIGHT: 0.2
; WIPE_START
G1 F14739.13
G1 X160.95 Y154.326 E-.38
; WIPE_END
G1 E-.02 F1800
; layer num/total_layer_count: 41/100
; update layer progress
M73 L41
M991 S0 P40 ;notify layer change
G17
G3 Z8.4 I1.217 J0 P1  F60000
;========Date 20250611========
; SKIPPABLE_START
; SKIPTYPE: timelapse
M622.1 S1 ; for prev firware, default turned on

M1002 judge_flag timelapse_record_flag
M622 J1

M400

 ; timelapse without wipe tower
    M971 S11 C10 O0
    M1004 S5 P1  ; external shutter

M623

; SKIPPABLE_END

; OBJECT_ID: 15
G1 X179.398 Y169.398
G1 Z8.2
G1 E.4 F1800
; FEATURE: Inner wall
G1 F1576
G1 X160.602 Y169.398 E.59805
G1 X160.602 Y150.602 E.59805
G1 X179.398 Y150.602 E.59805
G1 X179.398 Y169.338 E.59614
G1 X179.79 Y169.79 F60000
; FEATURE: Outer wall
; LINE_WIDTH: 0.42
G1 F1576
M204 S5000
G1 X160.21 Y169.79 E.57708
G1 X160.21 Y150.21 E.57708
G1 X179.79 Y150.21 E.57708
G1 X179.79 Y169.73 E.57531
; WIPE_START
G1 F12000
M204 S10000
G1 X178.79 Y169.733 E-.38
; WIPE_END
M73 P68 R12
G1 E-.02 F1800
G17
G3 Z8.6 I.765 J-.947 P1  F60000
G1 X160.95 Y155.326 Z8.6
G1 Z8.2
G1 E.4 F1800
; FEATURE: Sparse infill
; LINE_WIDTH: 0.45
G1 F1576
G1 X160.95 Y153.698 E.05181
G1 X163.698 Y150.95 E.12363
G1 X160.95 Y150.95 E.08742
G1 X179.05 Y169.05 E.81442
G1 X179.05 Y166.302 E.08742
G1 X176.302 Y169.05 E.12363
G1 X171.374 Y169.05 E.15681
G1 X160.95 Y158.626 E.46902
G1 X160.95 Y161.374 E.08742
G1 X171.374 Y150.95 E.46902
G1 X168.626 Y150.95 E.08742
G1 X179.05 Y161.374 E.46902
G1 X179.05 Y158.626 E.08742
G1 X168.626 Y169.05 E.46903
G1 X163.698 Y169.05 E.15681
G1 X160.95 Y166.302 E.12363
G1 X160.95 Y169.05 E.08742
G1 X179.05 Y150.95 E.81442
G1 X176.302 Y150.95 E.08742
G1 X179.05 Y153.698 E.12363
G1 X179.05 Y155.326 E.05181
; CHANGE_LAYER
; Z_HEIGHT: 8.4
; LAYER_HEIGHT: 0.2
; WIPE_START
G1 F14739.13
G1 X179.05 Y154.326 E-.38
; WIPE_END
G1 E-.02 F1800
; layer num/total_layer_count: 42/100
; update layer progress
M73 L42
M991 S0 P41 ;notify layer change
G17
G3 Z8.6 I1.217 J0 P1  F60000
;========Date 20250611========
; SKIPPABLE_START
; SKIPTYPE: timelapse
M622.1 S1 ; for prev firware, default turned on

M1002 judge_flag timelapse_record_flag
M622 J1

M400

 ; timelapse without wipe tower
    M971 S11 C10 O0
    M1004 S5 P1  ; external shutter

M623

; SKIPPABLE_END

; OBJECT_ID: 15
G1 X179.398 Y169.398
G1 Z8.4
G1 E.4 F1800
; FEATURE: Inner wall
G1 F1574
G1 X160.602 Y169.398 E.59805
G1 X160.602 Y150.602 E.59805
G1 X179.398 Y150.602 E.59805
G1 X179.398 Y169.338 E.59614
G1 X179.79 Y169.79 F60000
; FEATURE: Outer wall
; LINE_WIDTH: 0.42
G1 F1574
M204 S5000
G1 X160.21 Y169.79 E.57708
G1 X160.21 Y150.21 E.57708
G1 X179.79 Y150.21 E.57708
G1 X179.79 Y169.73 E.57531
; WIPE_START
G1 F12000
M204 S10000
G1 X178.79 Y169.733 E-.38
; WIPE_END
G1 E-.02 F1800
G17
G3 Z8.8 I1.217 J.022 P1  F60000
G1 X179.05 Y155.326 Z8.8
G1 Z8.4
G1 E.4 F1800
; FEATURE: Sparse infill
; LINE_WIDTH: 0.45
G1 F1574
G1 X179.05 Y153.698 E.05181
G1 X176.302 Y150.95 E.12363
G1 X179.05 Y150.95 E.08742
G1 X160.95 Y169.05 E.81442
G1 X160.95 Y166.302 E.08742
G1 X163.698 Y169.05 E.12363
G1 X168.626 Y169.05 E.15681
G1 X179.05 Y158.626 E.46903
G1 X179.05 Y161.374 E.08742
G1 X168.626 Y150.95 E.46902
G1 X171.374 Y150.95 E.08742
G1 X160.95 Y161.374 E.46902
G1 X160.95 Y158.626 E.08742
G1 X171.374 Y169.05 E.46902
G1 X176.302 Y169.05 E.15681
G1 X179.05 Y166.302 E.12363
G1 X179.05 Y169.05 E.08742
G1 X160.95 Y150.95 E.81442
G1 X163.698 Y150.95 E.08742
G1 X160.95 Y153.698 E.12363
G1 X160.95 Y155.326 E.05181
; CHANGE_LAYER
; Z_HEIGHT: 8.6
; LAYER_HEIGHT: 0.200001
; WIPE_START
G1 F14739.13
G1 X160.95 Y154.326 E-.38
; WIPE_END
G1 E-.02 F1800
; layer num/total_layer_count: 43/100
; update layer progress
M73 L43
M991 S0 P42 ;notify layer change
G17
G3 Z8.8 I1.217 J0 P1  F60000
;========Date 20250611========
; SKIPPABLE_START
; SKIPTYPE: timelapse
M622.1 S1 ; for prev firware, default turned on

M1002 judge_flag timelapse_record_flag
M622 J1

M400

 ; timelapse without wipe tower
    M971 S11 C10 O0
    M1004 S5 P1  ; external shutter

M623

; SKIPPABLE_END

; OBJECT_ID: 15
G1 X179.398 Y169.398
G1 Z8.6
G1 E.4 F1800
; FEATURE: Inner wall
G1 F1576
G1 X160.602 Y169.398 E.59805
G1 X160.602 Y150.602 E.59805
G1 X179.398 Y150.602 E.59805
G1 X179.398 Y169.338 E.59614
G1 X179.79 Y169.79 F60000
; FEATURE: Outer wall
; LINE_WIDTH: 0.42
G1 F1576
M204 S5000
G1 X160.21 Y169.79 E.57708
G1 X160.21 Y150.21 E.57708
G1 X179.79 Y150.21 E.57708
G1 X179.79 Y169.73 E.57531
; WIPE_START
M73 P69 R12
G1 F12000
M204 S10000
G1 X178.79 Y169.733 E-.38
; WIPE_END
G1 E-.02 F1800
G17
G3 Z9 I.765 J-.947 P1  F60000
G1 X160.95 Y155.326 Z9
G1 Z8.6
G1 E.4 F1800
; FEATURE: Sparse infill
; LINE_WIDTH: 0.45
G1 F1576
G1 X160.95 Y153.698 E.05181
G1 X163.698 Y150.95 E.12363
G1 X160.95 Y150.95 E.08742
G1 X179.05 Y169.05 E.81442
G1 X179.05 Y166.302 E.08742
G1 X176.302 Y169.05 E.12363
G1 X171.374 Y169.05 E.15681
G1 X160.95 Y158.626 E.46902
G1 X160.95 Y161.374 E.08742
G1 X171.374 Y150.95 E.46902
G1 X168.626 Y150.95 E.08742
G1 X179.05 Y161.374 E.46902
G1 X179.05 Y158.626 E.08742
G1 X168.626 Y169.05 E.46903
G1 X163.698 Y169.05 E.15681
G1 X160.95 Y166.302 E.12363
G1 X160.95 Y169.05 E.08742
G1 X179.05 Y150.95 E.81442
G1 X176.302 Y150.95 E.08742
G1 X179.05 Y153.698 E.12363
G1 X179.05 Y155.326 E.05181
; CHANGE_LAYER
; Z_HEIGHT: 8.8
; LAYER_HEIGHT: 0.2
; WIPE_START
G1 F14739.13
G1 X179.05 Y154.326 E-.38
; WIPE_END
G1 E-.02 F1800
; layer num/total_layer_count: 44/100
; update layer progress
M73 L44
M991 S0 P43 ;notify layer change
G17
G3 Z9 I1.217 J0 P1  F60000
;========Date 20250611========
; SKIPPABLE_START
; SKIPTYPE: timelapse
M622.1 S1 ; for prev firware, default turned on

M1002 judge_flag timelapse_record_flag
M622 J1

M400

 ; timelapse without wipe tower
    M971 S11 C10 O0
    M1004 S5 P1  ; external shutter

M623

; SKIPPABLE_END

; OBJECT_ID: 15
G1 X179.398 Y169.398
G1 Z8.8
G1 E.4 F1800
; FEATURE: Inner wall
G1 F1574
G1 X160.602 Y169.398 E.59805
G1 X160.602 Y150.602 E.59805
G1 X179.398 Y150.602 E.59805
G1 X179.398 Y169.338 E.59614
G1 X179.79 Y169.79 F60000
; FEATURE: Outer wall
; LINE_WIDTH: 0.42
G1 F1574
M204 S5000
G1 X160.21 Y169.79 E.57708
G1 X160.21 Y150.21 E.57708
G1 X179.79 Y150.21 E.57708
G1 X179.79 Y169.73 E.57531
; WIPE_START
G1 F12000
M204 S10000
G1 X178.79 Y169.733 E-.38
; WIPE_END
G1 E-.02 F1800
G17
G3 Z9.2 I1.217 J.022 P1  F60000
G1 X179.05 Y155.326 Z9.2
G1 Z8.8
G1 E.4 F1800
; FEATURE: Sparse infill
; LINE_WIDTH: 0.45
G1 F1574
G1 X179.05 Y153.698 E.05181
G1 X176.302 Y150.95 E.12363
G1 X179.05 Y150.95 E.08742
G1 X160.95 Y169.05 E.81442
G1 X160.95 Y166.302 E.08742
G1 X163.698 Y169.05 E.12363
G1 X168.626 Y169.05 E.15681
M73 P69 R11
G1 X179.05 Y158.626 E.46903
G1 X179.05 Y161.374 E.08742
G1 X168.626 Y150.95 E.46902
G1 X171.374 Y150.95 E.08742
G1 X160.95 Y161.374 E.46902
G1 X160.95 Y158.626 E.08742
G1 X171.374 Y169.05 E.46902
G1 X176.302 Y169.05 E.15681
G1 X179.05 Y166.302 E.12363
G1 X179.05 Y169.05 E.08742
G1 X160.95 Y150.95 E.81442
G1 X163.698 Y150.95 E.08742
G1 X160.95 Y153.698 E.12363
G1 X160.95 Y155.326 E.05181
; CHANGE_LAYER
; Z_HEIGHT: 9
; LAYER_HEIGHT: 0.2
; WIPE_START
G1 F14739.13
G1 X160.95 Y154.326 E-.38
; WIPE_END
G1 E-.02 F1800
; layer num/total_layer_count: 45/100
; update layer progress
M73 L45
M991 S0 P44 ;notify layer change
G17
G3 Z9.2 I1.217 J0 P1  F60000
;========Date 20250611========
; SKIPPABLE_START
; SKIPTYPE: timelapse
M622.1 S1 ; for prev firware, default turned on

M1002 judge_flag timelapse_record_flag
M622 J1

M400

 ; timelapse without wipe tower
    M971 S11 C10 O0
    M1004 S5 P1  ; external shutter

M623

; SKIPPABLE_END

; OBJECT_ID: 15
G1 X179.398 Y169.398
G1 Z9
G1 E.4 F1800
; FEATURE: Inner wall
G1 F1576
G1 X160.602 Y169.398 E.59805
G1 X160.602 Y150.602 E.59805
G1 X179.398 Y150.602 E.59805
G1 X179.398 Y169.338 E.59614
G1 X179.79 Y169.79 F60000
; FEATURE: Outer wall
; LINE_WIDTH: 0.42
G1 F1576
M204 S5000
G1 X160.21 Y169.79 E.57708
M73 P70 R11
G1 X160.21 Y150.21 E.57708
G1 X179.79 Y150.21 E.57708
G1 X179.79 Y169.73 E.57531
; WIPE_START
G1 F12000
M204 S10000
G1 X178.79 Y169.733 E-.38
; WIPE_END
G1 E-.02 F1800
G17
G3 Z9.4 I.765 J-.947 P1  F60000
G1 X160.95 Y155.326 Z9.4
G1 Z9
G1 E.4 F1800
; FEATURE: Sparse infill
; LINE_WIDTH: 0.45
G1 F1576
G1 X160.95 Y153.698 E.05181
G1 X163.698 Y150.95 E.12363
G1 X160.95 Y150.95 E.08742
G1 X179.05 Y169.05 E.81442
G1 X179.05 Y166.302 E.08742
G1 X176.302 Y169.05 E.12363
G1 X171.374 Y169.05 E.15681
G1 X160.95 Y158.626 E.46902
G1 X160.95 Y161.374 E.08742
G1 X171.374 Y150.95 E.46902
G1 X168.626 Y150.95 E.08742
G1 X179.05 Y161.374 E.46902
G1 X179.05 Y158.626 E.08742
G1 X168.626 Y169.05 E.46903
G1 X163.698 Y169.05 E.15681
G1 X160.95 Y166.302 E.12363
G1 X160.95 Y169.05 E.08742
G1 X179.05 Y150.95 E.81442
G1 X176.302 Y150.95 E.08742
G1 X179.05 Y153.698 E.12363
G1 X179.05 Y155.326 E.05181
; CHANGE_LAYER
; Z_HEIGHT: 9.2
; LAYER_HEIGHT: 0.2
; WIPE_START
G1 F14739.13
G1 X179.05 Y154.326 E-.38
; WIPE_END
G1 E-.02 F1800
; layer num/total_layer_count: 46/100
; update layer progress
M73 L46
M991 S0 P45 ;notify layer change
G17
G3 Z9.4 I1.217 J0 P1  F60000
;========Date 20250611========
; SKIPPABLE_START
; SKIPTYPE: timelapse
M622.1 S1 ; for prev firware, default turned on

M1002 judge_flag timelapse_record_flag
M622 J1

M400

 ; timelapse without wipe tower
    M971 S11 C10 O0
    M1004 S5 P1  ; external shutter

M623

; SKIPPABLE_END

; OBJECT_ID: 15
G1 X179.398 Y169.398
G1 Z9.2
G1 E.4 F1800
; FEATURE: Inner wall
G1 F1574
G1 X160.602 Y169.398 E.59805
G1 X160.602 Y150.602 E.59805
G1 X179.398 Y150.602 E.59805
G1 X179.398 Y169.338 E.59614
G1 X179.79 Y169.79 F60000
; FEATURE: Outer wall
; LINE_WIDTH: 0.42
G1 F1574
M204 S5000
G1 X160.21 Y169.79 E.57708
G1 X160.21 Y150.21 E.57708
G1 X179.79 Y150.21 E.57708
G1 X179.79 Y169.73 E.57531
; WIPE_START
G1 F12000
M204 S10000
G1 X178.79 Y169.733 E-.38
; WIPE_END
G1 E-.02 F1800
G17
G3 Z9.6 I1.217 J.022 P1  F60000
G1 X179.05 Y155.326 Z9.6
G1 Z9.2
G1 E.4 F1800
; FEATURE: Sparse infill
; LINE_WIDTH: 0.45
G1 F1574
G1 X179.05 Y153.698 E.05181
G1 X176.302 Y150.95 E.12363
G1 X179.05 Y150.95 E.08742
G1 X160.95 Y169.05 E.81442
G1 X160.95 Y166.302 E.08742
G1 X163.698 Y169.05 E.12363
G1 X168.626 Y169.05 E.15681
G1 X179.05 Y158.626 E.46903
G1 X179.05 Y161.374 E.08742
G1 X168.626 Y150.95 E.46902
G1 X171.374 Y150.95 E.08742
G1 X160.95 Y161.374 E.46902
G1 X160.95 Y158.626 E.08742
G1 X171.374 Y169.05 E.46902
G1 X176.302 Y169.05 E.15681
G1 X179.05 Y166.302 E.12363
G1 X179.05 Y169.05 E.08742
G1 X160.95 Y150.95 E.81442
G1 X163.698 Y150.95 E.08742
G1 X160.95 Y153.698 E.12363
G1 X160.95 Y155.326 E.05181
; CHANGE_LAYER
; Z_HEIGHT: 9.4
; LAYER_HEIGHT: 0.2
; WIPE_START
G1 F14739.13
G1 X160.95 Y154.326 E-.38
; WIPE_END
G1 E-.02 F1800
; layer num/total_layer_count: 47/100
; update layer progress
M73 L47
M991 S0 P46 ;notify layer change
G17
G3 Z9.6 I1.217 J0 P1  F60000
;========Date 20250611========
; SKIPPABLE_START
; SKIPTYPE: timelapse
M622.1 S1 ; for prev firware, default turned on

M1002 judge_flag timelapse_record_flag
M622 J1

M400

 ; timelapse without wipe tower
    M971 S11 C10 O0
    M1004 S5 P1  ; external shutter

M623

; SKIPPABLE_END

; OBJECT_ID: 15
G1 X179.398 Y169.398
G1 Z9.4
G1 E.4 F1800
; FEATURE: Inner wall
G1 F1576
G1 X160.602 Y169.398 E.59805
G1 X160.602 Y150.602 E.59805
G1 X179.398 Y150.602 E.59805
G1 X179.398 Y169.338 E.59614
G1 X179.79 Y169.79 F60000
; FEATURE: Outer wall
; LINE_WIDTH: 0.42
M73 P71 R11
G1 F1576
M204 S5000
G1 X160.21 Y169.79 E.57708
G1 X160.21 Y150.21 E.57708
G1 X179.79 Y150.21 E.57708
G1 X179.79 Y169.73 E.57531
; WIPE_START
G1 F12000
M204 S10000
G1 X178.79 Y169.733 E-.38
; WIPE_END
G1 E-.02 F1800
G17
G3 Z9.8 I.765 J-.947 P1  F60000
G1 X160.95 Y155.326 Z9.8
G1 Z9.4
G1 E.4 F1800
; FEATURE: Sparse infill
; LINE_WIDTH: 0.45
G1 F1576
G1 X160.95 Y153.698 E.05181
G1 X163.698 Y150.95 E.12363
G1 X160.95 Y150.95 E.08742
G1 X179.05 Y169.05 E.81442
G1 X179.05 Y166.302 E.08742
G1 X176.302 Y169.05 E.12363
G1 X171.374 Y169.05 E.15681
G1 X160.95 Y158.626 E.46902
G1 X160.95 Y161.374 E.08742
G1 X171.374 Y150.95 E.46902
G1 X168.626 Y150.95 E.08742
G1 X179.05 Y161.374 E.46902
G1 X179.05 Y158.626 E.08742
G1 X168.626 Y169.05 E.46903
G1 X163.698 Y169.05 E.15681
G1 X160.95 Y166.302 E.12363
G1 X160.95 Y169.05 E.08742
G1 X179.05 Y150.95 E.81442
G1 X176.302 Y150.95 E.08742
G1 X179.05 Y153.698 E.12363
G1 X179.05 Y155.326 E.05181
; CHANGE_LAYER
; Z_HEIGHT: 9.6
; LAYER_HEIGHT: 0.200001
; WIPE_START
G1 F14739.13
G1 X179.05 Y154.326 E-.38
; WIPE_END
G1 E-.02 F1800
; layer num/total_layer_count: 48/100
; update layer progress
M73 L48
M991 S0 P47 ;notify layer change
G17
G3 Z9.8 I1.217 J0 P1  F60000
;========Date 20250611========
; SKIPPABLE_START
; SKIPTYPE: timelapse
M622.1 S1 ; for prev firware, default turned on

M1002 judge_flag timelapse_record_flag
M622 J1

M400

 ; timelapse without wipe tower
    M971 S11 C10 O0
    M1004 S5 P1  ; external shutter

M623

; SKIPPABLE_END

; OBJECT_ID: 15
G1 X179.398 Y169.398
G1 Z9.6
G1 E.4 F1800
; FEATURE: Inner wall
G1 F1574
G1 X160.602 Y169.398 E.59805
G1 X160.602 Y150.602 E.59805
G1 X179.398 Y150.602 E.59805
G1 X179.398 Y169.338 E.59614
G1 X179.79 Y169.79 F60000
; FEATURE: Outer wall
; LINE_WIDTH: 0.42
G1 F1574
M204 S5000
G1 X160.21 Y169.79 E.57708
G1 X160.21 Y150.21 E.57708
G1 X179.79 Y150.21 E.57708
G1 X179.79 Y169.73 E.57531
; WIPE_START
G1 F12000
M204 S10000
G1 X178.79 Y169.733 E-.38
; WIPE_END
G1 E-.02 F1800
G17
G3 Z10 I1.217 J.022 P1  F60000
G1 X179.05 Y155.326 Z10
G1 Z9.6
G1 E.4 F1800
; FEATURE: Sparse infill
; LINE_WIDTH: 0.45
G1 F1574
G1 X179.05 Y153.698 E.05181
G1 X176.302 Y150.95 E.12363
G1 X179.05 Y150.95 E.08742
G1 X160.95 Y169.05 E.81442
G1 X160.95 Y166.302 E.08742
G1 X163.698 Y169.05 E.12363
G1 X168.626 Y169.05 E.15681
G1 X179.05 Y158.626 E.46903
G1 X179.05 Y161.374 E.08742
G1 X168.626 Y150.95 E.46902
G1 X171.374 Y150.95 E.08742
G1 X160.95 Y161.374 E.46902
G1 X160.95 Y158.626 E.08742
G1 X171.374 Y169.05 E.46902
G1 X176.302 Y169.05 E.15681
G1 X179.05 Y166.302 E.12363
G1 X179.05 Y169.05 E.08742
G1 X160.95 Y150.95 E.81442
G1 X163.698 Y150.95 E.08742
G1 X160.95 Y153.698 E.12363
G1 X160.95 Y155.326 E.05181
; CHANGE_LAYER
; Z_HEIGHT: 9.8
; LAYER_HEIGHT: 0.2
; WIPE_START
G1 F14739.13
G1 X160.95 Y154.326 E-.38
; WIPE_END
G1 E-.02 F1800
; layer num/total_layer_count: 49/100
; update layer progress
M73 L49
M991 S0 P48 ;notify layer change
G17
G3 Z10 I1.217 J0 P1  F60000
;========Date 20250611========
; SKIPPABLE_START
; SKIPTYPE: timelapse
M622.1 S1 ; for prev firware, default turned on

M1002 judge_flag timelapse_record_flag
M622 J1

M400

 ; timelapse without wipe tower
    M971 S11 C10 O0
    M1004 S5 P1  ; external shutter

M623

; SKIPPABLE_END

; OBJECT_ID: 15
G1 X179.398 Y169.398
G1 Z9.8
G1 E.4 F1800
; FEATURE: Inner wall
G1 F1576
G1 X160.602 Y169.398 E.59805
G1 X160.602 Y150.602 E.59805
G1 X179.398 Y150.602 E.59805
G1 X179.398 Y169.338 E.59614
M73 P72 R11
G1 X179.79 Y169.79 F60000
; FEATURE: Outer wall
; LINE_WIDTH: 0.42
G1 F1576
M204 S5000
G1 X160.21 Y169.79 E.57708
G1 X160.21 Y150.21 E.57708
G1 X179.79 Y150.21 E.57708
G1 X179.79 Y169.73 E.57531
; WIPE_START
G1 F12000
M204 S10000
G1 X178.79 Y169.733 E-.38
; WIPE_END
M73 P72 R10
G1 E-.02 F1800
G17
G3 Z10.2 I.765 J-.947 P1  F60000
G1 X160.95 Y155.326 Z10.2
G1 Z9.8
G1 E.4 F1800
; FEATURE: Sparse infill
; LINE_WIDTH: 0.45
G1 F1576
G1 X160.95 Y153.698 E.05181
G1 X163.698 Y150.95 E.12363
G1 X160.95 Y150.95 E.08742
G1 X179.05 Y169.05 E.81442
G1 X179.05 Y166.302 E.08742
G1 X176.302 Y169.05 E.12363
G1 X171.374 Y169.05 E.15681
G1 X160.95 Y158.626 E.46902
G1 X160.95 Y161.374 E.08742
G1 X171.374 Y150.95 E.46902
G1 X168.626 Y150.95 E.08742
G1 X179.05 Y161.374 E.46902
G1 X179.05 Y158.626 E.08742
G1 X168.626 Y169.05 E.46903
G1 X163.698 Y169.05 E.15681
G1 X160.95 Y166.302 E.12363
G1 X160.95 Y169.05 E.08742
G1 X179.05 Y150.95 E.81442
G1 X176.302 Y150.95 E.08742
G1 X179.05 Y153.698 E.12363
G1 X179.05 Y155.326 E.05181
; CHANGE_LAYER
; Z_HEIGHT: 10
; LAYER_HEIGHT: 0.2
; WIPE_START
G1 F14739.13
G1 X179.05 Y154.326 E-.38
; WIPE_END
G1 E-.02 F1800
; layer num/total_layer_count: 50/100
; update layer progress
M73 L50
M991 S0 P49 ;notify layer change
G17
G3 Z10.2 I1.217 J0 P1  F60000
;========Date 20250611========
; SKIPPABLE_START
; SKIPTYPE: timelapse
M622.1 S1 ; for prev firware, default turned on

M1002 judge_flag timelapse_record_flag
M622 J1

M400

 ; timelapse without wipe tower
    M971 S11 C10 O0
    M1004 S5 P1  ; external shutter

M623

; SKIPPABLE_END

; OBJECT_ID: 15
G1 X179.398 Y169.398
G1 Z10
G1 E.4 F1800
; FEATURE: Inner wall
G1 F1574
G1 X160.602 Y169.398 E.59805
G1 X160.602 Y150.602 E.59805
G1 X179.398 Y150.602 E.59805
G1 X179.398 Y169.338 E.59614
G1 X179.79 Y169.79 F60000
; FEATURE: Outer wall
; LINE_WIDTH: 0.42
G1 F1574
M204 S5000
G1 X160.21 Y169.79 E.57708
G1 X160.21 Y150.21 E.57708
G1 X179.79 Y150.21 E.57708
G1 X179.79 Y169.73 E.57531
; WIPE_START
G1 F12000
M204 S10000
G1 X178.79 Y169.733 E-.38
; WIPE_END
G1 E-.02 F1800
G17
G3 Z10.4 I1.217 J.022 P1  F60000
G1 X179.05 Y155.326 Z10.4
G1 Z10
G1 E.4 F1800
; FEATURE: Sparse infill
; LINE_WIDTH: 0.45
G1 F1574
G1 X179.05 Y153.698 E.05181
G1 X176.302 Y150.95 E.12363
G1 X179.05 Y150.95 E.08742
G1 X160.95 Y169.05 E.81442
G1 X160.95 Y166.302 E.08742
G1 X163.698 Y169.05 E.12363
G1 X168.626 Y169.05 E.15681
G1 X179.05 Y158.626 E.46903
G1 X179.05 Y161.374 E.08742
G1 X168.626 Y150.95 E.46902
G1 X171.374 Y150.95 E.08742
G1 X160.95 Y161.374 E.46902
G1 X160.95 Y158.626 E.08742
G1 X171.374 Y169.05 E.46902
G1 X176.302 Y169.05 E.15681
G1 X179.05 Y166.302 E.12363
G1 X179.05 Y169.05 E.08742
G1 X160.95 Y150.95 E.81442
G1 X163.698 Y150.95 E.08742
G1 X160.95 Y153.698 E.12363
G1 X160.95 Y155.326 E.05181
; CHANGE_LAYER
; Z_HEIGHT: 10.2
; LAYER_HEIGHT: 0.2
; WIPE_START
M73 P73 R10
G1 F14739.13
G1 X160.95 Y154.326 E-.38
; WIPE_END
G1 E-.02 F1800
; layer num/total_layer_count: 51/100
; update layer progress
M73 L51
M991 S0 P50 ;notify layer change
G17
G3 Z10.4 I1.217 J0 P1  F60000
;========Date 20250611========
; SKIPPABLE_START
; SKIPTYPE: timelapse
M622.1 S1 ; for prev firware, default turned on

M1002 judge_flag timelapse_record_flag
M622 J1

M400

 ; timelapse without wipe tower
    M971 S11 C10 O0
    M1004 S5 P1  ; external shutter

M623

; SKIPPABLE_END

; OBJECT_ID: 15
G1 X179.398 Y169.398
G1 Z10.2
G1 E.4 F1800
; FEATURE: Inner wall
G1 F1576
G1 X160.602 Y169.398 E.59805
G1 X160.602 Y150.602 E.59805
G1 X179.398 Y150.602 E.59805
G1 X179.398 Y169.338 E.59614
G1 X179.79 Y169.79 F60000
; FEATURE: Outer wall
; LINE_WIDTH: 0.42
G1 F1576
M204 S5000
G1 X160.21 Y169.79 E.57708
G1 X160.21 Y150.21 E.57708
G1 X179.79 Y150.21 E.57708
G1 X179.79 Y169.73 E.57531
; WIPE_START
G1 F12000
M204 S10000
G1 X178.79 Y169.733 E-.38
; WIPE_END
G1 E-.02 F1800
G17
G3 Z10.6 I.765 J-.947 P1  F60000
G1 X160.95 Y155.326 Z10.6
G1 Z10.2
G1 E.4 F1800
; FEATURE: Sparse infill
; LINE_WIDTH: 0.45
G1 F1576
G1 X160.95 Y153.698 E.05181
G1 X163.698 Y150.95 E.12363
G1 X160.95 Y150.95 E.08742
G1 X179.05 Y169.05 E.81442
G1 X179.05 Y166.302 E.08742
G1 X176.302 Y169.05 E.12363
G1 X171.374 Y169.05 E.15681
G1 X160.95 Y158.626 E.46902
G1 X160.95 Y161.374 E.08742
G1 X171.374 Y150.95 E.46902
G1 X168.626 Y150.95 E.08742
G1 X179.05 Y161.374 E.46902
G1 X179.05 Y158.626 E.08742
G1 X168.626 Y169.05 E.46903
G1 X163.698 Y169.05 E.15681
G1 X160.95 Y166.302 E.12363
G1 X160.95 Y169.05 E.08742
G1 X179.05 Y150.95 E.81442
G1 X176.302 Y150.95 E.08742
G1 X179.05 Y153.698 E.12363
G1 X179.05 Y155.326 E.05181
; CHANGE_LAYER
; Z_HEIGHT: 10.4
; LAYER_HEIGHT: 0.2
; WIPE_START
G1 F14739.13
G1 X179.05 Y154.326 E-.38
; WIPE_END
G1 E-.02 F1800
; layer num/total_layer_count: 52/100
; update layer progress
M73 L52
M991 S0 P51 ;notify layer change
G17
G3 Z10.6 I1.217 J0 P1  F60000
;========Date 20250611========
; SKIPPABLE_START
; SKIPTYPE: timelapse
M622.1 S1 ; for prev firware, default turned on

M1002 judge_flag timelapse_record_flag
M622 J1

M400

 ; timelapse without wipe tower
    M971 S11 C10 O0
    M1004 S5 P1  ; external shutter

M623

; SKIPPABLE_END

; OBJECT_ID: 15
G1 X179.398 Y169.398
G1 Z10.4
G1 E.4 F1800
; FEATURE: Inner wall
G1 F1574
G1 X160.602 Y169.398 E.59805
G1 X160.602 Y150.602 E.59805
G1 X179.398 Y150.602 E.59805
G1 X179.398 Y169.338 E.59614
G1 X179.79 Y169.79 F60000
; FEATURE: Outer wall
; LINE_WIDTH: 0.42
G1 F1574
M204 S5000
G1 X160.21 Y169.79 E.57708
G1 X160.21 Y150.21 E.57708
G1 X179.79 Y150.21 E.57708
G1 X179.79 Y169.73 E.57531
; WIPE_START
G1 F12000
M204 S10000
G1 X178.79 Y169.733 E-.38
; WIPE_END
G1 E-.02 F1800
G17
G3 Z10.8 I1.217 J.022 P1  F60000
G1 X179.05 Y155.326 Z10.8
G1 Z10.4
G1 E.4 F1800
; FEATURE: Sparse infill
; LINE_WIDTH: 0.45
G1 F1574
G1 X179.05 Y153.698 E.05181
G1 X176.302 Y150.95 E.12363
G1 X179.05 Y150.95 E.08742
G1 X160.95 Y169.05 E.81442
G1 X160.95 Y166.302 E.08742
G1 X163.698 Y169.05 E.12363
G1 X168.626 Y169.05 E.15681
G1 X179.05 Y158.626 E.46903
G1 X179.05 Y161.374 E.08742
G1 X168.626 Y150.95 E.46902
G1 X171.374 Y150.95 E.08742
G1 X160.95 Y161.374 E.46902
G1 X160.95 Y158.626 E.08742
G1 X171.374 Y169.05 E.46902
G1 X176.302 Y169.05 E.15681
G1 X179.05 Y166.302 E.12363
G1 X179.05 Y169.05 E.08742
G1 X160.95 Y150.95 E.81442
G1 X163.698 Y150.95 E.08742
M73 P74 R10
G1 X160.95 Y153.698 E.12363
G1 X160.95 Y155.326 E.05181
; CHANGE_LAYER
; Z_HEIGHT: 10.6
; LAYER_HEIGHT: 0.200001
; WIPE_START
G1 F14739.13
G1 X160.95 Y154.326 E-.38
; WIPE_END
G1 E-.02 F1800
; layer num/total_layer_count: 53/100
; update layer progress
M73 L53
M991 S0 P52 ;notify layer change
G17
G3 Z10.8 I1.217 J0 P1  F60000
;========Date 20250611========
; SKIPPABLE_START
; SKIPTYPE: timelapse
M622.1 S1 ; for prev firware, default turned on

M1002 judge_flag timelapse_record_flag
M622 J1

M400

 ; timelapse without wipe tower
    M971 S11 C10 O0
    M1004 S5 P1  ; external shutter

M623

; SKIPPABLE_END

; OBJECT_ID: 15
G1 X179.398 Y169.398
G1 Z10.6
G1 E.4 F1800
; FEATURE: Inner wall
G1 F1576
G1 X160.602 Y169.398 E.59805
G1 X160.602 Y150.602 E.59805
G1 X179.398 Y150.602 E.59805
G1 X179.398 Y169.338 E.59614
G1 X179.79 Y169.79 F60000
; FEATURE: Outer wall
; LINE_WIDTH: 0.42
G1 F1576
M204 S5000
G1 X160.21 Y169.79 E.57708
G1 X160.21 Y150.21 E.57708
G1 X179.79 Y150.21 E.57708
G1 X179.79 Y169.73 E.57531
; WIPE_START
G1 F12000
M204 S10000
G1 X178.79 Y169.733 E-.38
; WIPE_END
G1 E-.02 F1800
G17
G3 Z11 I.765 J-.947 P1  F60000
G1 X160.95 Y155.326 Z11
G1 Z10.6
G1 E.4 F1800
; FEATURE: Sparse infill
; LINE_WIDTH: 0.45
G1 F1576
G1 X160.95 Y153.698 E.05181
G1 X163.698 Y150.95 E.12363
G1 X160.95 Y150.95 E.08742
G1 X179.05 Y169.05 E.81442
G1 X179.05 Y166.302 E.08742
G1 X176.302 Y169.05 E.12363
G1 X171.374 Y169.05 E.15681
G1 X160.95 Y158.626 E.46902
G1 X160.95 Y161.374 E.08742
G1 X171.374 Y150.95 E.46902
G1 X168.626 Y150.95 E.08742
G1 X179.05 Y161.374 E.46902
G1 X179.05 Y158.626 E.08742
G1 X168.626 Y169.05 E.46903
G1 X163.698 Y169.05 E.15681
G1 X160.95 Y166.302 E.12363
G1 X160.95 Y169.05 E.08742
G1 X179.05 Y150.95 E.81442
G1 X176.302 Y150.95 E.08742
G1 X179.05 Y153.698 E.12363
G1 X179.05 Y155.326 E.05181
; CHANGE_LAYER
; Z_HEIGHT: 10.8
; LAYER_HEIGHT: 0.2
; WIPE_START
G1 F14739.13
G1 X179.05 Y154.326 E-.38
; WIPE_END
G1 E-.02 F1800
; layer num/total_layer_count: 54/100
; update layer progress
M73 L54
M991 S0 P53 ;notify layer change
G17
G3 Z11 I1.217 J0 P1  F60000
;========Date 20250611========
; SKIPPABLE_START
; SKIPTYPE: timelapse
M622.1 S1 ; for prev firware, default turned on

M1002 judge_flag timelapse_record_flag
M622 J1

M400

 ; timelapse without wipe tower
    M971 S11 C10 O0
    M1004 S5 P1  ; external shutter

M623

; SKIPPABLE_END

; OBJECT_ID: 15
G1 X179.398 Y169.398
G1 Z10.8
G1 E.4 F1800
; FEATURE: Inner wall
G1 F1574
G1 X160.602 Y169.398 E.59805
G1 X160.602 Y150.602 E.59805
G1 X179.398 Y150.602 E.59805
G1 X179.398 Y169.338 E.59614
G1 X179.79 Y169.79 F60000
; FEATURE: Outer wall
; LINE_WIDTH: 0.42
G1 F1574
M204 S5000
G1 X160.21 Y169.79 E.57708
M73 P74 R9
G1 X160.21 Y150.21 E.57708
G1 X179.79 Y150.21 E.57708
G1 X179.79 Y169.73 E.57531
; WIPE_START
G1 F12000
M204 S10000
G1 X178.79 Y169.733 E-.38
; WIPE_END
G1 E-.02 F1800
G17
G3 Z11.2 I1.217 J.022 P1  F60000
G1 X179.05 Y155.326 Z11.2
G1 Z10.8
G1 E.4 F1800
; FEATURE: Sparse infill
; LINE_WIDTH: 0.45
G1 F1574
G1 X179.05 Y153.698 E.05181
G1 X176.302 Y150.95 E.12363
G1 X179.05 Y150.95 E.08742
G1 X160.95 Y169.05 E.81442
G1 X160.95 Y166.302 E.08742
G1 X163.698 Y169.05 E.12363
G1 X168.626 Y169.05 E.15681
G1 X179.05 Y158.626 E.46903
G1 X179.05 Y161.374 E.08742
G1 X168.626 Y150.95 E.46902
G1 X171.374 Y150.95 E.08742
G1 X160.95 Y161.374 E.46902
G1 X160.95 Y158.626 E.08742
G1 X171.374 Y169.05 E.46902
G1 X176.302 Y169.05 E.15681
M73 P75 R9
G1 X179.05 Y166.302 E.12363
G1 X179.05 Y169.05 E.08742
G1 X160.95 Y150.95 E.81442
G1 X163.698 Y150.95 E.08742
G1 X160.95 Y153.698 E.12363
G1 X160.95 Y155.326 E.05181
; CHANGE_LAYER
; Z_HEIGHT: 11
; LAYER_HEIGHT: 0.2
; WIPE_START
G1 F14739.13
G1 X160.95 Y154.326 E-.38
; WIPE_END
G1 E-.02 F1800
; layer num/total_layer_count: 55/100
; update layer progress
M73 L55
M991 S0 P54 ;notify layer change
G17
G3 Z11.2 I1.217 J0 P1  F60000
;========Date 20250611========
; SKIPPABLE_START
; SKIPTYPE: timelapse
M622.1 S1 ; for prev firware, default turned on

M1002 judge_flag timelapse_record_flag
M622 J1

M400

 ; timelapse without wipe tower
    M971 S11 C10 O0
    M1004 S5 P1  ; external shutter

M623

; SKIPPABLE_END

; OBJECT_ID: 15
G1 X179.398 Y169.398
G1 Z11
G1 E.4 F1800
; FEATURE: Inner wall
G1 F1576
G1 X160.602 Y169.398 E.59805
G1 X160.602 Y150.602 E.59805
G1 X179.398 Y150.602 E.59805
G1 X179.398 Y169.338 E.59614
G1 X179.79 Y169.79 F60000
; FEATURE: Outer wall
; LINE_WIDTH: 0.42
G1 F1576
M204 S5000
G1 X160.21 Y169.79 E.57708
G1 X160.21 Y150.21 E.57708
G1 X179.79 Y150.21 E.57708
G1 X179.79 Y169.73 E.57531
; WIPE_START
G1 F12000
M204 S10000
G1 X178.79 Y169.733 E-.38
; WIPE_END
G1 E-.02 F1800
G17
G3 Z11.4 I.765 J-.947 P1  F60000
G1 X160.95 Y155.326 Z11.4
G1 Z11
G1 E.4 F1800
; FEATURE: Sparse infill
; LINE_WIDTH: 0.45
G1 F1576
G1 X160.95 Y153.698 E.05181
G1 X163.698 Y150.95 E.12363
G1 X160.95 Y150.95 E.08742
G1 X179.05 Y169.05 E.81442
G1 X179.05 Y166.302 E.08742
G1 X176.302 Y169.05 E.12363
G1 X171.374 Y169.05 E.15681
G1 X160.95 Y158.626 E.46902
G1 X160.95 Y161.374 E.08742
G1 X171.374 Y150.95 E.46902
G1 X168.626 Y150.95 E.08742
G1 X179.05 Y161.374 E.46902
G1 X179.05 Y158.626 E.08742
G1 X168.626 Y169.05 E.46903
G1 X163.698 Y169.05 E.15681
G1 X160.95 Y166.302 E.12363
G1 X160.95 Y169.05 E.08742
G1 X179.05 Y150.95 E.81442
G1 X176.302 Y150.95 E.08742
G1 X179.05 Y153.698 E.12363
G1 X179.05 Y155.326 E.05181
; CHANGE_LAYER
; Z_HEIGHT: 11.2
; LAYER_HEIGHT: 0.2
; WIPE_START
G1 F14739.13
G1 X179.05 Y154.326 E-.38
; WIPE_END
G1 E-.02 F1800
; layer num/total_layer_count: 56/100
; update layer progress
M73 L56
M991 S0 P55 ;notify layer change
G17
G3 Z11.4 I1.217 J0 P1  F60000
;========Date 20250611========
; SKIPPABLE_START
; SKIPTYPE: timelapse
M622.1 S1 ; for prev firware, default turned on

M1002 judge_flag timelapse_record_flag
M622 J1

M400

 ; timelapse without wipe tower
    M971 S11 C10 O0
    M1004 S5 P1  ; external shutter

M623

; SKIPPABLE_END

; OBJECT_ID: 15
G1 X179.398 Y169.398
G1 Z11.2
G1 E.4 F1800
; FEATURE: Inner wall
G1 F1574
G1 X160.602 Y169.398 E.59805
G1 X160.602 Y150.602 E.59805
G1 X179.398 Y150.602 E.59805
G1 X179.398 Y169.338 E.59614
G1 X179.79 Y169.79 F60000
; FEATURE: Outer wall
; LINE_WIDTH: 0.42
G1 F1574
M204 S5000
G1 X160.21 Y169.79 E.57708
G1 X160.21 Y150.21 E.57708
G1 X179.79 Y150.21 E.57708
G1 X179.79 Y169.73 E.57531
; WIPE_START
G1 F12000
M204 S10000
G1 X178.79 Y169.733 E-.38
; WIPE_END
G1 E-.02 F1800
G17
G3 Z11.6 I1.217 J.022 P1  F60000
G1 X179.05 Y155.326 Z11.6
G1 Z11.2
G1 E.4 F1800
; FEATURE: Sparse infill
; LINE_WIDTH: 0.45
G1 F1574
G1 X179.05 Y153.698 E.05181
G1 X176.302 Y150.95 E.12363
G1 X179.05 Y150.95 E.08742
G1 X160.95 Y169.05 E.81442
G1 X160.95 Y166.302 E.08742
G1 X163.698 Y169.05 E.12363
G1 X168.626 Y169.05 E.15681
G1 X179.05 Y158.626 E.46903
G1 X179.05 Y161.374 E.08742
G1 X168.626 Y150.95 E.46902
G1 X171.374 Y150.95 E.08742
G1 X160.95 Y161.374 E.46902
G1 X160.95 Y158.626 E.08742
M73 P76 R9
G1 X171.374 Y169.05 E.46902
G1 X176.302 Y169.05 E.15681
G1 X179.05 Y166.302 E.12363
G1 X179.05 Y169.05 E.08742
G1 X160.95 Y150.95 E.81442
G1 X163.698 Y150.95 E.08742
G1 X160.95 Y153.698 E.12363
G1 X160.95 Y155.326 E.05181
; CHANGE_LAYER
; Z_HEIGHT: 11.4
; LAYER_HEIGHT: 0.2
; WIPE_START
G1 F14739.13
G1 X160.95 Y154.326 E-.38
; WIPE_END
G1 E-.02 F1800
; layer num/total_layer_count: 57/100
; update layer progress
M73 L57
M991 S0 P56 ;notify layer change
G17
G3 Z11.6 I1.217 J0 P1  F60000
;========Date 20250611========
; SKIPPABLE_START
; SKIPTYPE: timelapse
M622.1 S1 ; for prev firware, default turned on

M1002 judge_flag timelapse_record_flag
M622 J1

M400

 ; timelapse without wipe tower
    M971 S11 C10 O0
    M1004 S5 P1  ; external shutter

M623

; SKIPPABLE_END

; OBJECT_ID: 15
G1 X179.398 Y169.398
G1 Z11.4
G1 E.4 F1800
; FEATURE: Inner wall
G1 F1576
G1 X160.602 Y169.398 E.59805
G1 X160.602 Y150.602 E.59805
G1 X179.398 Y150.602 E.59805
G1 X179.398 Y169.338 E.59614
G1 X179.79 Y169.79 F60000
; FEATURE: Outer wall
; LINE_WIDTH: 0.42
G1 F1576
M204 S5000
G1 X160.21 Y169.79 E.57708
G1 X160.21 Y150.21 E.57708
G1 X179.79 Y150.21 E.57708
G1 X179.79 Y169.73 E.57531
; WIPE_START
G1 F12000
M204 S10000
G1 X178.79 Y169.733 E-.38
; WIPE_END
G1 E-.02 F1800
G17
G3 Z11.8 I.765 J-.947 P1  F60000
G1 X160.95 Y155.326 Z11.8
G1 Z11.4
G1 E.4 F1800
; FEATURE: Sparse infill
; LINE_WIDTH: 0.45
G1 F1576
G1 X160.95 Y153.698 E.05181
G1 X163.698 Y150.95 E.12363
G1 X160.95 Y150.95 E.08742
G1 X179.05 Y169.05 E.81442
G1 X179.05 Y166.302 E.08742
G1 X176.302 Y169.05 E.12363
G1 X171.374 Y169.05 E.15681
G1 X160.95 Y158.626 E.46902
G1 X160.95 Y161.374 E.08742
G1 X171.374 Y150.95 E.46902
G1 X168.626 Y150.95 E.08742
G1 X179.05 Y161.374 E.46902
G1 X179.05 Y158.626 E.08742
G1 X168.626 Y169.05 E.46903
G1 X163.698 Y169.05 E.15681
G1 X160.95 Y166.302 E.12363
G1 X160.95 Y169.05 E.08742
G1 X179.05 Y150.95 E.81442
G1 X176.302 Y150.95 E.08742
G1 X179.05 Y153.698 E.12363
G1 X179.05 Y155.326 E.05181
; CHANGE_LAYER
; Z_HEIGHT: 11.6
; LAYER_HEIGHT: 0.200001
; WIPE_START
G1 F14739.13
G1 X179.05 Y154.326 E-.38
; WIPE_END
G1 E-.02 F1800
; layer num/total_layer_count: 58/100
; update layer progress
M73 L58
M991 S0 P57 ;notify layer change
G17
G3 Z11.8 I1.217 J0 P1  F60000
;========Date 20250611========
; SKIPPABLE_START
; SKIPTYPE: timelapse
M622.1 S1 ; for prev firware, default turned on

M1002 judge_flag timelapse_record_flag
M622 J1

M400

 ; timelapse without wipe tower
    M971 S11 C10 O0
    M1004 S5 P1  ; external shutter

M623

; SKIPPABLE_END

; OBJECT_ID: 15
G1 X179.398 Y169.398
G1 Z11.6
G1 E.4 F1800
; FEATURE: Inner wall
G1 F1574
G1 X160.602 Y169.398 E.59805
G1 X160.602 Y150.602 E.59805
G1 X179.398 Y150.602 E.59805
G1 X179.398 Y169.338 E.59614
G1 X179.79 Y169.79 F60000
; FEATURE: Outer wall
; LINE_WIDTH: 0.42
G1 F1574
M204 S5000
G1 X160.21 Y169.79 E.57708
G1 X160.21 Y150.21 E.57708
G1 X179.79 Y150.21 E.57708
G1 X179.79 Y169.73 E.57531
; WIPE_START
G1 F12000
M204 S10000
G1 X178.79 Y169.733 E-.38
; WIPE_END
G1 E-.02 F1800
G17
G3 Z12 I1.217 J.022 P1  F60000
G1 X179.05 Y155.326 Z12
G1 Z11.6
G1 E.4 F1800
; FEATURE: Sparse infill
; LINE_WIDTH: 0.45
G1 F1574
G1 X179.05 Y153.698 E.05181
G1 X176.302 Y150.95 E.12363
G1 X179.05 Y150.95 E.08742
G1 X160.95 Y169.05 E.81442
G1 X160.95 Y166.302 E.08742
G1 X163.698 Y169.05 E.12363
G1 X168.626 Y169.05 E.15681
G1 X179.05 Y158.626 E.46903
G1 X179.05 Y161.374 E.08742
M73 P77 R9
G1 X168.626 Y150.95 E.46902
G1 X171.374 Y150.95 E.08742
G1 X160.95 Y161.374 E.46902
G1 X160.95 Y158.626 E.08742
G1 X171.374 Y169.05 E.46902
G1 X176.302 Y169.05 E.15681
G1 X179.05 Y166.302 E.12363
G1 X179.05 Y169.05 E.08742
G1 X160.95 Y150.95 E.81442
G1 X163.698 Y150.95 E.08742
G1 X160.95 Y153.698 E.12363
G1 X160.95 Y155.326 E.05181
; CHANGE_LAYER
; Z_HEIGHT: 11.8
; LAYER_HEIGHT: 0.2
; WIPE_START
G1 F14739.13
G1 X160.95 Y154.326 E-.38
; WIPE_END
G1 E-.02 F1800
; layer num/total_layer_count: 59/100
; update layer progress
M73 L59
M991 S0 P58 ;notify layer change
G17
G3 Z12 I1.217 J0 P1  F60000
;========Date 20250611========
; SKIPPABLE_START
; SKIPTYPE: timelapse
M622.1 S1 ; for prev firware, default turned on

M1002 judge_flag timelapse_record_flag
M622 J1

M400

 ; timelapse without wipe tower
    M971 S11 C10 O0
    M1004 S5 P1  ; external shutter

M623

; SKIPPABLE_END

; OBJECT_ID: 15
G1 X179.398 Y169.398
G1 Z11.8
G1 E.4 F1800
; FEATURE: Inner wall
G1 F1576
G1 X160.602 Y169.398 E.59805
G1 X160.602 Y150.602 E.59805
G1 X179.398 Y150.602 E.59805
G1 X179.398 Y169.338 E.59614
G1 X179.79 Y169.79 F60000
; FEATURE: Outer wall
; LINE_WIDTH: 0.42
M73 P77 R8
G1 F1576
M204 S5000
G1 X160.21 Y169.79 E.57708
G1 X160.21 Y150.21 E.57708
G1 X179.79 Y150.21 E.57708
G1 X179.79 Y169.73 E.57531
; WIPE_START
G1 F12000
M204 S10000
G1 X178.79 Y169.733 E-.38
; WIPE_END
G1 E-.02 F1800
G17
G3 Z12.2 I.765 J-.947 P1  F60000
G1 X160.95 Y155.326 Z12.2
G1 Z11.8
G1 E.4 F1800
; FEATURE: Sparse infill
; LINE_WIDTH: 0.45
G1 F1576
G1 X160.95 Y153.698 E.05181
G1 X163.698 Y150.95 E.12363
G1 X160.95 Y150.95 E.08742
G1 X179.05 Y169.05 E.81442
G1 X179.05 Y166.302 E.08742
G1 X176.302 Y169.05 E.12363
G1 X171.374 Y169.05 E.15681
G1 X160.95 Y158.626 E.46902
G1 X160.95 Y161.374 E.08742
G1 X171.374 Y150.95 E.46902
G1 X168.626 Y150.95 E.08742
G1 X179.05 Y161.374 E.46902
G1 X179.05 Y158.626 E.08742
G1 X168.626 Y169.05 E.46903
G1 X163.698 Y169.05 E.15681
G1 X160.95 Y166.302 E.12363
G1 X160.95 Y169.05 E.08742
G1 X179.05 Y150.95 E.81442
G1 X176.302 Y150.95 E.08742
G1 X179.05 Y153.698 E.12363
G1 X179.05 Y155.326 E.05181
; CHANGE_LAYER
; Z_HEIGHT: 12
; LAYER_HEIGHT: 0.2
; WIPE_START
G1 F14739.13
G1 X179.05 Y154.326 E-.38
; WIPE_END
G1 E-.02 F1800
; layer num/total_layer_count: 60/100
; update layer progress
M73 L60
M991 S0 P59 ;notify layer change
G17
G3 Z12.2 I1.217 J0 P1  F60000
;========Date 20250611========
; SKIPPABLE_START
; SKIPTYPE: timelapse
M622.1 S1 ; for prev firware, default turned on

M1002 judge_flag timelapse_record_flag
M622 J1

M400

 ; timelapse without wipe tower
    M971 S11 C10 O0
    M1004 S5 P1  ; external shutter

M623

; SKIPPABLE_END

; OBJECT_ID: 15
G1 X179.398 Y169.398
G1 Z12
G1 E.4 F1800
; FEATURE: Inner wall
G1 F1574
G1 X160.602 Y169.398 E.59805
G1 X160.602 Y150.602 E.59805
G1 X179.398 Y150.602 E.59805
G1 X179.398 Y169.338 E.59614
G1 X179.79 Y169.79 F60000
; FEATURE: Outer wall
; LINE_WIDTH: 0.42
G1 F1574
M204 S5000
G1 X160.21 Y169.79 E.57708
G1 X160.21 Y150.21 E.57708
G1 X179.79 Y150.21 E.57708
G1 X179.79 Y169.73 E.57531
; WIPE_START
G1 F12000
M204 S10000
G1 X178.79 Y169.733 E-.38
; WIPE_END
G1 E-.02 F1800
G17
G3 Z12.4 I1.217 J.022 P1  F60000
G1 X179.05 Y155.326 Z12.4
G1 Z12
G1 E.4 F1800
; FEATURE: Sparse infill
; LINE_WIDTH: 0.45
G1 F1574
G1 X179.05 Y153.698 E.05181
G1 X176.302 Y150.95 E.12363
G1 X179.05 Y150.95 E.08742
G1 X160.95 Y169.05 E.81442
G1 X160.95 Y166.302 E.08742
G1 X163.698 Y169.05 E.12363
G1 X168.626 Y169.05 E.15681
M73 P78 R8
G1 X179.05 Y158.626 E.46903
G1 X179.05 Y161.374 E.08742
G1 X168.626 Y150.95 E.46902
G1 X171.374 Y150.95 E.08742
G1 X160.95 Y161.374 E.46902
G1 X160.95 Y158.626 E.08742
G1 X171.374 Y169.05 E.46902
G1 X176.302 Y169.05 E.15681
G1 X179.05 Y166.302 E.12363
G1 X179.05 Y169.05 E.08742
G1 X160.95 Y150.95 E.81442
G1 X163.698 Y150.95 E.08742
G1 X160.95 Y153.698 E.12363
G1 X160.95 Y155.326 E.05181
; CHANGE_LAYER
; Z_HEIGHT: 12.2
; LAYER_HEIGHT: 0.2
; WIPE_START
G1 F14739.13
G1 X160.95 Y154.326 E-.38
; WIPE_END
G1 E-.02 F1800
; layer num/total_layer_count: 61/100
; update layer progress
M73 L61
M991 S0 P60 ;notify layer change
G17
G3 Z12.4 I1.217 J0 P1  F60000
;========Date 20250611========
; SKIPPABLE_START
; SKIPTYPE: timelapse
M622.1 S1 ; for prev firware, default turned on

M1002 judge_flag timelapse_record_flag
M622 J1

M400

 ; timelapse without wipe tower
    M971 S11 C10 O0
    M1004 S5 P1  ; external shutter

M623

; SKIPPABLE_END

; OBJECT_ID: 15
G1 X179.398 Y169.398
G1 Z12.2
G1 E.4 F1800
; FEATURE: Inner wall
G1 F1576
G1 X160.602 Y169.398 E.59805
G1 X160.602 Y150.602 E.59805
G1 X179.398 Y150.602 E.59805
G1 X179.398 Y169.338 E.59614
G1 X179.79 Y169.79 F60000
; FEATURE: Outer wall
; LINE_WIDTH: 0.42
G1 F1576
M204 S5000
G1 X160.21 Y169.79 E.57708
G1 X160.21 Y150.21 E.57708
G1 X179.79 Y150.21 E.57708
G1 X179.79 Y169.73 E.57531
; WIPE_START
G1 F12000
M204 S10000
G1 X178.79 Y169.733 E-.38
; WIPE_END
G1 E-.02 F1800
G17
G3 Z12.6 I.765 J-.947 P1  F60000
G1 X160.95 Y155.326 Z12.6
G1 Z12.2
G1 E.4 F1800
; FEATURE: Sparse infill
; LINE_WIDTH: 0.45
G1 F1576
G1 X160.95 Y153.698 E.05181
G1 X163.698 Y150.95 E.12363
G1 X160.95 Y150.95 E.08742
G1 X179.05 Y169.05 E.81442
G1 X179.05 Y166.302 E.08742
G1 X176.302 Y169.05 E.12363
G1 X171.374 Y169.05 E.15681
G1 X160.95 Y158.626 E.46902
G1 X160.95 Y161.374 E.08742
G1 X171.374 Y150.95 E.46902
G1 X168.626 Y150.95 E.08742
G1 X179.05 Y161.374 E.46902
G1 X179.05 Y158.626 E.08742
G1 X168.626 Y169.05 E.46903
G1 X163.698 Y169.05 E.15681
G1 X160.95 Y166.302 E.12363
G1 X160.95 Y169.05 E.08742
G1 X179.05 Y150.95 E.81442
G1 X176.302 Y150.95 E.08742
G1 X179.05 Y153.698 E.12363
G1 X179.05 Y155.326 E.05181
; CHANGE_LAYER
; Z_HEIGHT: 12.4
; LAYER_HEIGHT: 0.2
; WIPE_START
G1 F14739.13
G1 X179.05 Y154.326 E-.38
; WIPE_END
G1 E-.02 F1800
; layer num/total_layer_count: 62/100
; update layer progress
M73 L62
M991 S0 P61 ;notify layer change
G17
G3 Z12.6 I1.217 J0 P1  F60000
;========Date 20250611========
; SKIPPABLE_START
; SKIPTYPE: timelapse
M622.1 S1 ; for prev firware, default turned on

M1002 judge_flag timelapse_record_flag
M622 J1

M400

 ; timelapse without wipe tower
    M971 S11 C10 O0
    M1004 S5 P1  ; external shutter

M623

; SKIPPABLE_END

; OBJECT_ID: 15
G1 X179.398 Y169.398
G1 Z12.4
G1 E.4 F1800
; FEATURE: Inner wall
G1 F1574
G1 X160.602 Y169.398 E.59805
G1 X160.602 Y150.602 E.59805
G1 X179.398 Y150.602 E.59805
G1 X179.398 Y169.338 E.59614
G1 X179.79 Y169.79 F60000
; FEATURE: Outer wall
; LINE_WIDTH: 0.42
G1 F1574
M204 S5000
G1 X160.21 Y169.79 E.57708
G1 X160.21 Y150.21 E.57708
G1 X179.79 Y150.21 E.57708
G1 X179.79 Y169.73 E.57531
; WIPE_START
G1 F12000
M204 S10000
G1 X178.79 Y169.733 E-.38
; WIPE_END
G1 E-.02 F1800
G17
M73 P79 R8
G3 Z12.8 I1.217 J.022 P1  F60000
G1 X179.05 Y155.326 Z12.8
G1 Z12.4
G1 E.4 F1800
; FEATURE: Sparse infill
; LINE_WIDTH: 0.45
G1 F1574
G1 X179.05 Y153.698 E.05181
G1 X176.302 Y150.95 E.12363
G1 X179.05 Y150.95 E.08742
G1 X160.95 Y169.05 E.81442
G1 X160.95 Y166.302 E.08742
G1 X163.698 Y169.05 E.12363
G1 X168.626 Y169.05 E.15681
G1 X179.05 Y158.626 E.46903
G1 X179.05 Y161.374 E.08742
G1 X168.626 Y150.95 E.46902
G1 X171.374 Y150.95 E.08742
G1 X160.95 Y161.374 E.46902
G1 X160.95 Y158.626 E.08742
G1 X171.374 Y169.05 E.46902
G1 X176.302 Y169.05 E.15681
G1 X179.05 Y166.302 E.12363
G1 X179.05 Y169.05 E.08742
G1 X160.95 Y150.95 E.81442
G1 X163.698 Y150.95 E.08742
G1 X160.95 Y153.698 E.12363
G1 X160.95 Y155.326 E.05181
; CHANGE_LAYER
; Z_HEIGHT: 12.6
; LAYER_HEIGHT: 0.200001
; WIPE_START
G1 F14739.13
G1 X160.95 Y154.326 E-.38
; WIPE_END
G1 E-.02 F1800
; layer num/total_layer_count: 63/100
; update layer progress
M73 L63
M991 S0 P62 ;notify layer change
G17
G3 Z12.8 I1.217 J0 P1  F60000
;========Date 20250611========
; SKIPPABLE_START
; SKIPTYPE: timelapse
M622.1 S1 ; for prev firware, default turned on

M1002 judge_flag timelapse_record_flag
M622 J1

M400

 ; timelapse without wipe tower
    M971 S11 C10 O0
    M1004 S5 P1  ; external shutter

M623

; SKIPPABLE_END

; OBJECT_ID: 15
G1 X179.398 Y169.398
G1 Z12.6
G1 E.4 F1800
; FEATURE: Inner wall
G1 F1576
G1 X160.602 Y169.398 E.59805
G1 X160.602 Y150.602 E.59805
G1 X179.398 Y150.602 E.59805
G1 X179.398 Y169.338 E.59614
G1 X179.79 Y169.79 F60000
; FEATURE: Outer wall
; LINE_WIDTH: 0.42
G1 F1576
M204 S5000
G1 X160.21 Y169.79 E.57708
G1 X160.21 Y150.21 E.57708
G1 X179.79 Y150.21 E.57708
G1 X179.79 Y169.73 E.57531
; WIPE_START
G1 F12000
M204 S10000
G1 X178.79 Y169.733 E-.38
; WIPE_END
G1 E-.02 F1800
G17
G3 Z13 I.765 J-.947 P1  F60000
G1 X160.95 Y155.326 Z13
G1 Z12.6
G1 E.4 F1800
; FEATURE: Sparse infill
; LINE_WIDTH: 0.45
G1 F1576
G1 X160.95 Y153.698 E.05181
G1 X163.698 Y150.95 E.12363
G1 X160.95 Y150.95 E.08742
G1 X179.05 Y169.05 E.81442
G1 X179.05 Y166.302 E.08742
G1 X176.302 Y169.05 E.12363
G1 X171.374 Y169.05 E.15681
G1 X160.95 Y158.626 E.46902
G1 X160.95 Y161.374 E.08742
G1 X171.374 Y150.95 E.46902
G1 X168.626 Y150.95 E.08742
G1 X179.05 Y161.374 E.46902
G1 X179.05 Y158.626 E.08742
G1 X168.626 Y169.05 E.46903
G1 X163.698 Y169.05 E.15681
G1 X160.95 Y166.302 E.12363
G1 X160.95 Y169.05 E.08742
G1 X179.05 Y150.95 E.81442
G1 X176.302 Y150.95 E.08742
G1 X179.05 Y153.698 E.12363
G1 X179.05 Y155.326 E.05181
; CHANGE_LAYER
; Z_HEIGHT: 12.8
; LAYER_HEIGHT: 0.2
; WIPE_START
M73 P79 R7
G1 F14739.13
G1 X179.05 Y154.326 E-.38
; WIPE_END
G1 E-.02 F1800
; layer num/total_layer_count: 64/100
; update layer progress
M73 L64
M991 S0 P63 ;notify layer change
G17
G3 Z13 I1.217 J0 P1  F60000
;========Date 20250611========
; SKIPPABLE_START
; SKIPTYPE: timelapse
M622.1 S1 ; for prev firware, default turned on

M1002 judge_flag timelapse_record_flag
M622 J1

M400

 ; timelapse without wipe tower
    M971 S11 C10 O0
    M1004 S5 P1  ; external shutter

M623

; SKIPPABLE_END

; OBJECT_ID: 15
G1 X179.398 Y169.398
G1 Z12.8
G1 E.4 F1800
; FEATURE: Inner wall
G1 F1574
G1 X160.602 Y169.398 E.59805
G1 X160.602 Y150.602 E.59805
G1 X179.398 Y150.602 E.59805
G1 X179.398 Y169.338 E.59614
G1 X179.79 Y169.79 F60000
; FEATURE: Outer wall
; LINE_WIDTH: 0.42
G1 F1574
M204 S5000
G1 X160.21 Y169.79 E.57708
G1 X160.21 Y150.21 E.57708
G1 X179.79 Y150.21 E.57708
G1 X179.79 Y169.73 E.57531
; WIPE_START
G1 F12000
M204 S10000
G1 X178.79 Y169.733 E-.38
; WIPE_END
M73 P80 R7
G1 E-.02 F1800
G17
G3 Z13.2 I1.217 J.022 P1  F60000
G1 X179.05 Y155.326 Z13.2
G1 Z12.8
G1 E.4 F1800
; FEATURE: Sparse infill
; LINE_WIDTH: 0.45
G1 F1574
G1 X179.05 Y153.698 E.05181
G1 X176.302 Y150.95 E.12363
G1 X179.05 Y150.95 E.08742
G1 X160.95 Y169.05 E.81442
G1 X160.95 Y166.302 E.08742
G1 X163.698 Y169.05 E.12363
G1 X168.626 Y169.05 E.15681
G1 X179.05 Y158.626 E.46903
G1 X179.05 Y161.374 E.08742
G1 X168.626 Y150.95 E.46902
G1 X171.374 Y150.95 E.08742
G1 X160.95 Y161.374 E.46902
G1 X160.95 Y158.626 E.08742
G1 X171.374 Y169.05 E.46902
G1 X176.302 Y169.05 E.15681
G1 X179.05 Y166.302 E.12363
G1 X179.05 Y169.05 E.08742
G1 X160.95 Y150.95 E.81442
G1 X163.698 Y150.95 E.08742
G1 X160.95 Y153.698 E.12363
G1 X160.95 Y155.326 E.05181
; CHANGE_LAYER
; Z_HEIGHT: 13
; LAYER_HEIGHT: 0.2
; WIPE_START
G1 F14739.13
G1 X160.95 Y154.326 E-.38
; WIPE_END
G1 E-.02 F1800
; layer num/total_layer_count: 65/100
; update layer progress
M73 L65
M991 S0 P64 ;notify layer change
G17
G3 Z13.2 I1.217 J0 P1  F60000
;========Date 20250611========
; SKIPPABLE_START
; SKIPTYPE: timelapse
M622.1 S1 ; for prev firware, default turned on

M1002 judge_flag timelapse_record_flag
M622 J1

M400

 ; timelapse without wipe tower
    M971 S11 C10 O0
    M1004 S5 P1  ; external shutter

M623

; SKIPPABLE_END

; OBJECT_ID: 15
G1 X179.398 Y169.398
G1 Z13
G1 E.4 F1800
; FEATURE: Inner wall
G1 F1576
G1 X160.602 Y169.398 E.59805
G1 X160.602 Y150.602 E.59805
G1 X179.398 Y150.602 E.59805
G1 X179.398 Y169.338 E.59614
G1 X179.79 Y169.79 F60000
; FEATURE: Outer wall
; LINE_WIDTH: 0.42
G1 F1576
M204 S5000
G1 X160.21 Y169.79 E.57708
G1 X160.21 Y150.21 E.57708
G1 X179.79 Y150.21 E.57708
G1 X179.79 Y169.73 E.57531
; WIPE_START
G1 F12000
M204 S10000
G1 X178.79 Y169.733 E-.38
; WIPE_END
G1 E-.02 F1800
G17
G3 Z13.4 I.765 J-.947 P1  F60000
G1 X160.95 Y155.326 Z13.4
G1 Z13
G1 E.4 F1800
; FEATURE: Sparse infill
; LINE_WIDTH: 0.45
G1 F1576
G1 X160.95 Y153.698 E.05181
G1 X163.698 Y150.95 E.12363
G1 X160.95 Y150.95 E.08742
G1 X179.05 Y169.05 E.81442
G1 X179.05 Y166.302 E.08742
G1 X176.302 Y169.05 E.12363
G1 X171.374 Y169.05 E.15681
G1 X160.95 Y158.626 E.46902
G1 X160.95 Y161.374 E.08742
G1 X171.374 Y150.95 E.46902
G1 X168.626 Y150.95 E.08742
G1 X179.05 Y161.374 E.46902
G1 X179.05 Y158.626 E.08742
G1 X168.626 Y169.05 E.46903
G1 X163.698 Y169.05 E.15681
G1 X160.95 Y166.302 E.12363
G1 X160.95 Y169.05 E.08742
G1 X179.05 Y150.95 E.81442
G1 X176.302 Y150.95 E.08742
G1 X179.05 Y153.698 E.12363
G1 X179.05 Y155.326 E.05181
; CHANGE_LAYER
; Z_HEIGHT: 13.2
; LAYER_HEIGHT: 0.2
; WIPE_START
G1 F14739.13
G1 X179.05 Y154.326 E-.38
; WIPE_END
G1 E-.02 F1800
; layer num/total_layer_count: 66/100
; update layer progress
M73 L66
M991 S0 P65 ;notify layer change
G17
G3 Z13.4 I1.217 J0 P1  F60000
;========Date 20250611========
; SKIPPABLE_START
; SKIPTYPE: timelapse
M622.1 S1 ; for prev firware, default turned on

M1002 judge_flag timelapse_record_flag
M622 J1

M400

 ; timelapse without wipe tower
    M971 S11 C10 O0
    M1004 S5 P1  ; external shutter

M623

; SKIPPABLE_END

; OBJECT_ID: 15
G1 X179.398 Y169.398
G1 Z13.2
G1 E.4 F1800
; FEATURE: Inner wall
G1 F1574
G1 X160.602 Y169.398 E.59805
G1 X160.602 Y150.602 E.59805
G1 X179.398 Y150.602 E.59805
G1 X179.398 Y169.338 E.59614
G1 X179.79 Y169.79 F60000
; FEATURE: Outer wall
; LINE_WIDTH: 0.42
G1 F1574
M204 S5000
G1 X160.21 Y169.79 E.57708
G1 X160.21 Y150.21 E.57708
G1 X179.79 Y150.21 E.57708
G1 X179.79 Y169.73 E.57531
; WIPE_START
M73 P81 R7
G1 F12000
M204 S10000
G1 X178.79 Y169.733 E-.38
; WIPE_END
G1 E-.02 F1800
G17
G3 Z13.6 I1.217 J.022 P1  F60000
G1 X179.05 Y155.326 Z13.6
G1 Z13.2
G1 E.4 F1800
; FEATURE: Sparse infill
; LINE_WIDTH: 0.45
G1 F1574
G1 X179.05 Y153.698 E.05181
G1 X176.302 Y150.95 E.12363
G1 X179.05 Y150.95 E.08742
G1 X160.95 Y169.05 E.81442
G1 X160.95 Y166.302 E.08742
G1 X163.698 Y169.05 E.12363
G1 X168.626 Y169.05 E.15681
G1 X179.05 Y158.626 E.46903
G1 X179.05 Y161.374 E.08742
G1 X168.626 Y150.95 E.46902
G1 X171.374 Y150.95 E.08742
G1 X160.95 Y161.374 E.46902
G1 X160.95 Y158.626 E.08742
G1 X171.374 Y169.05 E.46902
G1 X176.302 Y169.05 E.15681
G1 X179.05 Y166.302 E.12363
G1 X179.05 Y169.05 E.08742
G1 X160.95 Y150.95 E.81442
G1 X163.698 Y150.95 E.08742
G1 X160.95 Y153.698 E.12363
G1 X160.95 Y155.326 E.05181
; CHANGE_LAYER
; Z_HEIGHT: 13.4
; LAYER_HEIGHT: 0.2
; WIPE_START
G1 F14739.13
G1 X160.95 Y154.326 E-.38
; WIPE_END
G1 E-.02 F1800
; layer num/total_layer_count: 67/100
; update layer progress
M73 L67
M991 S0 P66 ;notify layer change
G17
G3 Z13.6 I1.217 J0 P1  F60000
;========Date 20250611========
; SKIPPABLE_START
; SKIPTYPE: timelapse
M622.1 S1 ; for prev firware, default turned on

M1002 judge_flag timelapse_record_flag
M622 J1

M400

 ; timelapse without wipe tower
    M971 S11 C10 O0
    M1004 S5 P1  ; external shutter

M623

; SKIPPABLE_END

; OBJECT_ID: 15
G1 X179.398 Y169.398
G1 Z13.4
G1 E.4 F1800
; FEATURE: Inner wall
G1 F1576
G1 X160.602 Y169.398 E.59805
G1 X160.602 Y150.602 E.59805
G1 X179.398 Y150.602 E.59805
G1 X179.398 Y169.338 E.59614
G1 X179.79 Y169.79 F60000
; FEATURE: Outer wall
; LINE_WIDTH: 0.42
G1 F1576
M204 S5000
G1 X160.21 Y169.79 E.57708
G1 X160.21 Y150.21 E.57708
G1 X179.79 Y150.21 E.57708
G1 X179.79 Y169.73 E.57531
; WIPE_START
G1 F12000
M204 S10000
G1 X178.79 Y169.733 E-.38
; WIPE_END
G1 E-.02 F1800
G17
G3 Z13.8 I.765 J-.947 P1  F60000
G1 X160.95 Y155.326 Z13.8
G1 Z13.4
G1 E.4 F1800
; FEATURE: Sparse infill
; LINE_WIDTH: 0.45
G1 F1576
G1 X160.95 Y153.698 E.05181
G1 X163.698 Y150.95 E.12363
G1 X160.95 Y150.95 E.08742
G1 X179.05 Y169.05 E.81442
G1 X179.05 Y166.302 E.08742
G1 X176.302 Y169.05 E.12363
G1 X171.374 Y169.05 E.15681
G1 X160.95 Y158.626 E.46902
G1 X160.95 Y161.374 E.08742
G1 X171.374 Y150.95 E.46902
G1 X168.626 Y150.95 E.08742
G1 X179.05 Y161.374 E.46902
G1 X179.05 Y158.626 E.08742
G1 X168.626 Y169.05 E.46903
G1 X163.698 Y169.05 E.15681
G1 X160.95 Y166.302 E.12363
G1 X160.95 Y169.05 E.08742
G1 X179.05 Y150.95 E.81442
G1 X176.302 Y150.95 E.08742
G1 X179.05 Y153.698 E.12363
G1 X179.05 Y155.326 E.05181
; CHANGE_LAYER
; Z_HEIGHT: 13.6
; LAYER_HEIGHT: 0.200001
; WIPE_START
G1 F14739.13
G1 X179.05 Y154.326 E-.38
; WIPE_END
G1 E-.02 F1800
; layer num/total_layer_count: 68/100
; update layer progress
M73 L68
M991 S0 P67 ;notify layer change
G17
G3 Z13.8 I1.217 J0 P1  F60000
;========Date 20250611========
; SKIPPABLE_START
; SKIPTYPE: timelapse
M622.1 S1 ; for prev firware, default turned on

M1002 judge_flag timelapse_record_flag
M622 J1

M400

 ; timelapse without wipe tower
    M971 S11 C10 O0
    M1004 S5 P1  ; external shutter

M623

; SKIPPABLE_END

; OBJECT_ID: 15
G1 X179.398 Y169.398
G1 Z13.6
G1 E.4 F1800
; FEATURE: Inner wall
G1 F1574
G1 X160.602 Y169.398 E.59805
G1 X160.602 Y150.602 E.59805
G1 X179.398 Y150.602 E.59805
G1 X179.398 Y169.338 E.59614
G1 X179.79 Y169.79 F60000
; FEATURE: Outer wall
; LINE_WIDTH: 0.42
G1 F1574
M204 S5000
G1 X160.21 Y169.79 E.57708
M73 P82 R7
G1 X160.21 Y150.21 E.57708
G1 X179.79 Y150.21 E.57708
G1 X179.79 Y169.73 E.57531
; WIPE_START
G1 F12000
M204 S10000
G1 X178.79 Y169.733 E-.38
; WIPE_END
G1 E-.02 F1800
G17
G3 Z14 I1.217 J.022 P1  F60000
G1 X179.05 Y155.326 Z14
G1 Z13.6
G1 E.4 F1800
; FEATURE: Sparse infill
; LINE_WIDTH: 0.45
G1 F1574
G1 X179.05 Y153.698 E.05181
G1 X176.302 Y150.95 E.12363
G1 X179.05 Y150.95 E.08742
G1 X160.95 Y169.05 E.81442
G1 X160.95 Y166.302 E.08742
G1 X163.698 Y169.05 E.12363
G1 X168.626 Y169.05 E.15681
G1 X179.05 Y158.626 E.46903
G1 X179.05 Y161.374 E.08742
G1 X168.626 Y150.95 E.46902
G1 X171.374 Y150.95 E.08742
G1 X160.95 Y161.374 E.46902
G1 X160.95 Y158.626 E.08742
G1 X171.374 Y169.05 E.46902
G1 X176.302 Y169.05 E.15681
M73 P82 R6
G1 X179.05 Y166.302 E.12363
G1 X179.05 Y169.05 E.08742
G1 X160.95 Y150.95 E.81442
G1 X163.698 Y150.95 E.08742
G1 X160.95 Y153.698 E.12363
G1 X160.95 Y155.326 E.05181
; CHANGE_LAYER
; Z_HEIGHT: 13.8
; LAYER_HEIGHT: 0.2
; WIPE_START
G1 F14739.13
G1 X160.95 Y154.326 E-.38
; WIPE_END
G1 E-.02 F1800
; layer num/total_layer_count: 69/100
; update layer progress
M73 L69
M991 S0 P68 ;notify layer change
G17
G3 Z14 I1.217 J0 P1  F60000
;========Date 20250611========
; SKIPPABLE_START
; SKIPTYPE: timelapse
M622.1 S1 ; for prev firware, default turned on

M1002 judge_flag timelapse_record_flag
M622 J1

M400

 ; timelapse without wipe tower
    M971 S11 C10 O0
    M1004 S5 P1  ; external shutter

M623

; SKIPPABLE_END

; OBJECT_ID: 15
G1 X179.398 Y169.398
G1 Z13.8
G1 E.4 F1800
; FEATURE: Inner wall
G1 F1576
G1 X160.602 Y169.398 E.59805
G1 X160.602 Y150.602 E.59805
G1 X179.398 Y150.602 E.59805
G1 X179.398 Y169.338 E.59614
G1 X179.79 Y169.79 F60000
; FEATURE: Outer wall
; LINE_WIDTH: 0.42
G1 F1576
M204 S5000
G1 X160.21 Y169.79 E.57708
G1 X160.21 Y150.21 E.57708
G1 X179.79 Y150.21 E.57708
G1 X179.79 Y169.73 E.57531
; WIPE_START
G1 F12000
M204 S10000
G1 X178.79 Y169.733 E-.38
; WIPE_END
G1 E-.02 F1800
G17
G3 Z14.2 I.765 J-.947 P1  F60000
G1 X160.95 Y155.326 Z14.2
G1 Z13.8
G1 E.4 F1800
; FEATURE: Sparse infill
; LINE_WIDTH: 0.45
G1 F1576
G1 X160.95 Y153.698 E.05181
G1 X163.698 Y150.95 E.12363
G1 X160.95 Y150.95 E.08742
G1 X179.05 Y169.05 E.81442
G1 X179.05 Y166.302 E.08742
G1 X176.302 Y169.05 E.12363
G1 X171.374 Y169.05 E.15681
G1 X160.95 Y158.626 E.46902
G1 X160.95 Y161.374 E.08742
G1 X171.374 Y150.95 E.46902
G1 X168.626 Y150.95 E.08742
G1 X179.05 Y161.374 E.46902
G1 X179.05 Y158.626 E.08742
G1 X168.626 Y169.05 E.46903
G1 X163.698 Y169.05 E.15681
G1 X160.95 Y166.302 E.12363
G1 X160.95 Y169.05 E.08742
G1 X179.05 Y150.95 E.81442
G1 X176.302 Y150.95 E.08742
G1 X179.05 Y153.698 E.12363
G1 X179.05 Y155.326 E.05181
; CHANGE_LAYER
; Z_HEIGHT: 14
; LAYER_HEIGHT: 0.2
; WIPE_START
G1 F14739.13
G1 X179.05 Y154.326 E-.38
; WIPE_END
G1 E-.02 F1800
; layer num/total_layer_count: 70/100
; update layer progress
M73 L70
M991 S0 P69 ;notify layer change
G17
G3 Z14.2 I1.217 J0 P1  F60000
;========Date 20250611========
; SKIPPABLE_START
; SKIPTYPE: timelapse
M622.1 S1 ; for prev firware, default turned on

M1002 judge_flag timelapse_record_flag
M622 J1

M400

 ; timelapse without wipe tower
    M971 S11 C10 O0
    M1004 S5 P1  ; external shutter

M623

; SKIPPABLE_END

; OBJECT_ID: 15
G1 X179.398 Y169.398
G1 Z14
G1 E.4 F1800
; FEATURE: Inner wall
G1 F1574
G1 X160.602 Y169.398 E.59805
G1 X160.602 Y150.602 E.59805
G1 X179.398 Y150.602 E.59805
G1 X179.398 Y169.338 E.59614
G1 X179.79 Y169.79 F60000
; FEATURE: Outer wall
; LINE_WIDTH: 0.42
G1 F1574
M204 S5000
M73 P83 R6
G1 X160.21 Y169.79 E.57708
G1 X160.21 Y150.21 E.57708
G1 X179.79 Y150.21 E.57708
G1 X179.79 Y169.73 E.57531
; WIPE_START
G1 F12000
M204 S10000
G1 X178.79 Y169.733 E-.38
; WIPE_END
G1 E-.02 F1800
G17
G3 Z14.4 I1.217 J.022 P1  F60000
G1 X179.05 Y155.326 Z14.4
G1 Z14
G1 E.4 F1800
; FEATURE: Sparse infill
; LINE_WIDTH: 0.45
G1 F1574
G1 X179.05 Y153.698 E.05181
G1 X176.302 Y150.95 E.12363
G1 X179.05 Y150.95 E.08742
G1 X160.95 Y169.05 E.81442
G1 X160.95 Y166.302 E.08742
G1 X163.698 Y169.05 E.12363
G1 X168.626 Y169.05 E.15681
G1 X179.05 Y158.626 E.46903
G1 X179.05 Y161.374 E.08742
G1 X168.626 Y150.95 E.46902
G1 X171.374 Y150.95 E.08742
G1 X160.95 Y161.374 E.46902
G1 X160.95 Y158.626 E.08742
G1 X171.374 Y169.05 E.46902
G1 X176.302 Y169.05 E.15681
G1 X179.05 Y166.302 E.12363
G1 X179.05 Y169.05 E.08742
G1 X160.95 Y150.95 E.81442
G1 X163.698 Y150.95 E.08742
G1 X160.95 Y153.698 E.12363
G1 X160.95 Y155.326 E.05181
; CHANGE_LAYER
; Z_HEIGHT: 14.2
; LAYER_HEIGHT: 0.2
; WIPE_START
G1 F14739.13
G1 X160.95 Y154.326 E-.38
; WIPE_END
G1 E-.02 F1800
; layer num/total_layer_count: 71/100
; update layer progress
M73 L71
M991 S0 P70 ;notify layer change
G17
G3 Z14.4 I1.217 J0 P1  F60000
;========Date 20250611========
; SKIPPABLE_START
; SKIPTYPE: timelapse
M622.1 S1 ; for prev firware, default turned on

M1002 judge_flag timelapse_record_flag
M622 J1

M400

 ; timelapse without wipe tower
    M971 S11 C10 O0
    M1004 S5 P1  ; external shutter

M623

; SKIPPABLE_END

; OBJECT_ID: 15
G1 X179.398 Y169.398
G1 Z14.2
G1 E.4 F1800
; FEATURE: Inner wall
G1 F1576
G1 X160.602 Y169.398 E.59805
G1 X160.602 Y150.602 E.59805
G1 X179.398 Y150.602 E.59805
G1 X179.398 Y169.338 E.59614
G1 X179.79 Y169.79 F60000
; FEATURE: Outer wall
; LINE_WIDTH: 0.42
G1 F1576
M204 S5000
G1 X160.21 Y169.79 E.57708
G1 X160.21 Y150.21 E.57708
G1 X179.79 Y150.21 E.57708
G1 X179.79 Y169.73 E.57531
; WIPE_START
G1 F12000
M204 S10000
G1 X178.79 Y169.733 E-.38
; WIPE_END
G1 E-.02 F1800
G17
G3 Z14.6 I.765 J-.947 P1  F60000
G1 X160.95 Y155.326 Z14.6
G1 Z14.2
G1 E.4 F1800
; FEATURE: Sparse infill
; LINE_WIDTH: 0.45
G1 F1576
G1 X160.95 Y153.698 E.05181
G1 X163.698 Y150.95 E.12363
G1 X160.95 Y150.95 E.08742
G1 X179.05 Y169.05 E.81442
G1 X179.05 Y166.302 E.08742
G1 X176.302 Y169.05 E.12363
G1 X171.374 Y169.05 E.15681
G1 X160.95 Y158.626 E.46902
G1 X160.95 Y161.374 E.08742
G1 X171.374 Y150.95 E.46902
G1 X168.626 Y150.95 E.08742
G1 X179.05 Y161.374 E.46902
G1 X179.05 Y158.626 E.08742
G1 X168.626 Y169.05 E.46903
G1 X163.698 Y169.05 E.15681
G1 X160.95 Y166.302 E.12363
G1 X160.95 Y169.05 E.08742
G1 X179.05 Y150.95 E.81442
G1 X176.302 Y150.95 E.08742
G1 X179.05 Y153.698 E.12363
G1 X179.05 Y155.326 E.05181
; CHANGE_LAYER
; Z_HEIGHT: 14.4
; LAYER_HEIGHT: 0.2
; WIPE_START
G1 F14739.13
G1 X179.05 Y154.326 E-.38
; WIPE_END
G1 E-.02 F1800
; layer num/total_layer_count: 72/100
; update layer progress
M73 L72
M991 S0 P71 ;notify layer change
G17
G3 Z14.6 I1.217 J0 P1  F60000
;========Date 20250611========
; SKIPPABLE_START
; SKIPTYPE: timelapse
M622.1 S1 ; for prev firware, default turned on

M1002 judge_flag timelapse_record_flag
M622 J1

M400

 ; timelapse without wipe tower
    M971 S11 C10 O0
    M1004 S5 P1  ; external shutter

M623

; SKIPPABLE_END

; OBJECT_ID: 15
G1 X179.398 Y169.398
G1 Z14.4
G1 E.4 F1800
; FEATURE: Inner wall
G1 F1574
G1 X160.602 Y169.398 E.59805
G1 X160.602 Y150.602 E.59805
G1 X179.398 Y150.602 E.59805
G1 X179.398 Y169.338 E.59614
M73 P84 R6
G1 X179.79 Y169.79 F60000
; FEATURE: Outer wall
; LINE_WIDTH: 0.42
G1 F1574
M204 S5000
G1 X160.21 Y169.79 E.57708
G1 X160.21 Y150.21 E.57708
G1 X179.79 Y150.21 E.57708
G1 X179.79 Y169.73 E.57531
; WIPE_START
G1 F12000
M204 S10000
G1 X178.79 Y169.733 E-.38
; WIPE_END
G1 E-.02 F1800
G17
G3 Z14.8 I1.217 J.022 P1  F60000
G1 X179.05 Y155.326 Z14.8
G1 Z14.4
G1 E.4 F1800
; FEATURE: Sparse infill
; LINE_WIDTH: 0.45
G1 F1574
G1 X179.05 Y153.698 E.05181
G1 X176.302 Y150.95 E.12363
G1 X179.05 Y150.95 E.08742
G1 X160.95 Y169.05 E.81442
G1 X160.95 Y166.302 E.08742
G1 X163.698 Y169.05 E.12363
G1 X168.626 Y169.05 E.15681
G1 X179.05 Y158.626 E.46903
G1 X179.05 Y161.374 E.08742
G1 X168.626 Y150.95 E.46902
G1 X171.374 Y150.95 E.08742
G1 X160.95 Y161.374 E.46902
G1 X160.95 Y158.626 E.08742
G1 X171.374 Y169.05 E.46902
G1 X176.302 Y169.05 E.15681
G1 X179.05 Y166.302 E.12363
G1 X179.05 Y169.05 E.08742
G1 X160.95 Y150.95 E.81442
G1 X163.698 Y150.95 E.08742
G1 X160.95 Y153.698 E.12363
G1 X160.95 Y155.326 E.05181
; CHANGE_LAYER
; Z_HEIGHT: 14.6
; LAYER_HEIGHT: 0.200001
; WIPE_START
G1 F14739.13
G1 X160.95 Y154.326 E-.38
; WIPE_END
G1 E-.02 F1800
; layer num/total_layer_count: 73/100
; update layer progress
M73 L73
M991 S0 P72 ;notify layer change
G17
G3 Z14.8 I1.217 J0 P1  F60000
;========Date 20250611========
; SKIPPABLE_START
; SKIPTYPE: timelapse
M622.1 S1 ; for prev firware, default turned on

M1002 judge_flag timelapse_record_flag
M622 J1

M400

 ; timelapse without wipe tower
    M971 S11 C10 O0
    M1004 S5 P1  ; external shutter

M623

; SKIPPABLE_END

; OBJECT_ID: 15
G1 X179.398 Y169.398
G1 Z14.6
G1 E.4 F1800
; FEATURE: Inner wall
G1 F1576
G1 X160.602 Y169.398 E.59805
G1 X160.602 Y150.602 E.59805
G1 X179.398 Y150.602 E.59805
G1 X179.398 Y169.338 E.59614
G1 X179.79 Y169.79 F60000
; FEATURE: Outer wall
; LINE_WIDTH: 0.42
G1 F1576
M204 S5000
G1 X160.21 Y169.79 E.57708
G1 X160.21 Y150.21 E.57708
G1 X179.79 Y150.21 E.57708
G1 X179.79 Y169.73 E.57531
; WIPE_START
G1 F12000
M204 S10000
G1 X178.79 Y169.733 E-.38
; WIPE_END
G1 E-.02 F1800
G17
G3 Z15 I.765 J-.947 P1  F60000
G1 X160.95 Y155.326 Z15
G1 Z14.6
G1 E.4 F1800
; FEATURE: Sparse infill
; LINE_WIDTH: 0.45
G1 F1576
G1 X160.95 Y153.698 E.05181
G1 X163.698 Y150.95 E.12363
G1 X160.95 Y150.95 E.08742
G1 X179.05 Y169.05 E.81442
G1 X179.05 Y166.302 E.08742
G1 X176.302 Y169.05 E.12363
G1 X171.374 Y169.05 E.15681
G1 X160.95 Y158.626 E.46902
G1 X160.95 Y161.374 E.08742
G1 X171.374 Y150.95 E.46902
M73 P84 R5
G1 X168.626 Y150.95 E.08742
G1 X179.05 Y161.374 E.46902
G1 X179.05 Y158.626 E.08742
G1 X168.626 Y169.05 E.46903
G1 X163.698 Y169.05 E.15681
G1 X160.95 Y166.302 E.12363
G1 X160.95 Y169.05 E.08742
G1 X179.05 Y150.95 E.81442
G1 X176.302 Y150.95 E.08742
G1 X179.05 Y153.698 E.12363
G1 X179.05 Y155.326 E.05181
; CHANGE_LAYER
; Z_HEIGHT: 14.8
; LAYER_HEIGHT: 0.2
; WIPE_START
M73 P85 R5
G1 F14739.13
G1 X179.05 Y154.326 E-.38
; WIPE_END
G1 E-.02 F1800
; layer num/total_layer_count: 74/100
; update layer progress
M73 L74
M991 S0 P73 ;notify layer change
G17
G3 Z15 I1.217 J0 P1  F60000
;========Date 20250611========
; SKIPPABLE_START
; SKIPTYPE: timelapse
M622.1 S1 ; for prev firware, default turned on

M1002 judge_flag timelapse_record_flag
M622 J1

M400

 ; timelapse without wipe tower
    M971 S11 C10 O0
    M1004 S5 P1  ; external shutter

M623

; SKIPPABLE_END

; OBJECT_ID: 15
G1 X179.398 Y169.398
G1 Z14.8
G1 E.4 F1800
; FEATURE: Inner wall
G1 F1574
G1 X160.602 Y169.398 E.59805
G1 X160.602 Y150.602 E.59805
G1 X179.398 Y150.602 E.59805
G1 X179.398 Y169.338 E.59614
G1 X179.79 Y169.79 F60000
; FEATURE: Outer wall
; LINE_WIDTH: 0.42
G1 F1574
M204 S5000
G1 X160.21 Y169.79 E.57708
G1 X160.21 Y150.21 E.57708
G1 X179.79 Y150.21 E.57708
G1 X179.79 Y169.73 E.57531
; WIPE_START
G1 F12000
M204 S10000
G1 X178.79 Y169.733 E-.38
; WIPE_END
G1 E-.02 F1800
G17
G3 Z15.2 I1.217 J.022 P1  F60000
G1 X179.05 Y155.326 Z15.2
G1 Z14.8
G1 E.4 F1800
; FEATURE: Sparse infill
; LINE_WIDTH: 0.45
G1 F1574
G1 X179.05 Y153.698 E.05181
G1 X176.302 Y150.95 E.12363
G1 X179.05 Y150.95 E.08742
G1 X160.95 Y169.05 E.81442
G1 X160.95 Y166.302 E.08742
G1 X163.698 Y169.05 E.12363
G1 X168.626 Y169.05 E.15681
G1 X179.05 Y158.626 E.46903
G1 X179.05 Y161.374 E.08742
G1 X168.626 Y150.95 E.46902
G1 X171.374 Y150.95 E.08742
G1 X160.95 Y161.374 E.46902
G1 X160.95 Y158.626 E.08742
G1 X171.374 Y169.05 E.46902
G1 X176.302 Y169.05 E.15681
G1 X179.05 Y166.302 E.12363
G1 X179.05 Y169.05 E.08742
G1 X160.95 Y150.95 E.81442
G1 X163.698 Y150.95 E.08742
G1 X160.95 Y153.698 E.12363
G1 X160.95 Y155.326 E.05181
; CHANGE_LAYER
; Z_HEIGHT: 15
; LAYER_HEIGHT: 0.2
; WIPE_START
G1 F14739.13
G1 X160.95 Y154.326 E-.38
; WIPE_END
G1 E-.02 F1800
; layer num/total_layer_count: 75/100
; update layer progress
M73 L75
M991 S0 P74 ;notify layer change
G17
G3 Z15.2 I1.217 J0 P1  F60000
;========Date 20250611========
; SKIPPABLE_START
; SKIPTYPE: timelapse
M622.1 S1 ; for prev firware, default turned on

M1002 judge_flag timelapse_record_flag
M622 J1

M400

 ; timelapse without wipe tower
    M971 S11 C10 O0
    M1004 S5 P1  ; external shutter

M623

; SKIPPABLE_END

; OBJECT_ID: 15
G1 X179.398 Y169.398
G1 Z15
G1 E.4 F1800
; FEATURE: Inner wall
G1 F1576
G1 X160.602 Y169.398 E.59805
G1 X160.602 Y150.602 E.59805
G1 X179.398 Y150.602 E.59805
G1 X179.398 Y169.338 E.59614
G1 X179.79 Y169.79 F60000
; FEATURE: Outer wall
; LINE_WIDTH: 0.42
G1 F1576
M204 S5000
G1 X160.21 Y169.79 E.57708
G1 X160.21 Y150.21 E.57708
G1 X179.79 Y150.21 E.57708
G1 X179.79 Y169.73 E.57531
; WIPE_START
G1 F12000
M204 S10000
G1 X178.79 Y169.733 E-.38
; WIPE_END
G1 E-.02 F1800
G17
G3 Z15.4 I.765 J-.947 P1  F60000
G1 X160.95 Y155.326 Z15.4
G1 Z15
G1 E.4 F1800
; FEATURE: Sparse infill
; LINE_WIDTH: 0.45
G1 F1576
G1 X160.95 Y153.698 E.05181
G1 X163.698 Y150.95 E.12363
G1 X160.95 Y150.95 E.08742
G1 X179.05 Y169.05 E.81442
G1 X179.05 Y166.302 E.08742
G1 X176.302 Y169.05 E.12363
G1 X171.374 Y169.05 E.15681
G1 X160.95 Y158.626 E.46902
G1 X160.95 Y161.374 E.08742
G1 X171.374 Y150.95 E.46902
G1 X168.626 Y150.95 E.08742
G1 X179.05 Y161.374 E.46902
G1 X179.05 Y158.626 E.08742
G1 X168.626 Y169.05 E.46903
G1 X163.698 Y169.05 E.15681
G1 X160.95 Y166.302 E.12363
G1 X160.95 Y169.05 E.08742
G1 X179.05 Y150.95 E.81442
G1 X176.302 Y150.95 E.08742
G1 X179.05 Y153.698 E.12363
M73 P86 R5
G1 X179.05 Y155.326 E.05181
; CHANGE_LAYER
; Z_HEIGHT: 15.2
; LAYER_HEIGHT: 0.2
; WIPE_START
G1 F14739.13
G1 X179.05 Y154.326 E-.38
; WIPE_END
G1 E-.02 F1800
; layer num/total_layer_count: 76/100
; update layer progress
M73 L76
M991 S0 P75 ;notify layer change
G17
G3 Z15.4 I1.217 J0 P1  F60000
;========Date 20250611========
; SKIPPABLE_START
; SKIPTYPE: timelapse
M622.1 S1 ; for prev firware, default turned on

M1002 judge_flag timelapse_record_flag
M622 J1

M400

 ; timelapse without wipe tower
    M971 S11 C10 O0
    M1004 S5 P1  ; external shutter

M623

; SKIPPABLE_END

; OBJECT_ID: 15
G1 X179.398 Y169.398
G1 Z15.2
G1 E.4 F1800
; FEATURE: Inner wall
G1 F1574
G1 X160.602 Y169.398 E.59805
G1 X160.602 Y150.602 E.59805
G1 X179.398 Y150.602 E.59805
G1 X179.398 Y169.338 E.59614
G1 X179.79 Y169.79 F60000
; FEATURE: Outer wall
; LINE_WIDTH: 0.42
G1 F1574
M204 S5000
G1 X160.21 Y169.79 E.57708
G1 X160.21 Y150.21 E.57708
G1 X179.79 Y150.21 E.57708
G1 X179.79 Y169.73 E.57531
; WIPE_START
G1 F12000
M204 S10000
G1 X178.79 Y169.733 E-.38
; WIPE_END
G1 E-.02 F1800
G17
G3 Z15.6 I1.217 J.022 P1  F60000
G1 X179.05 Y155.326 Z15.6
G1 Z15.2
G1 E.4 F1800
; FEATURE: Sparse infill
; LINE_WIDTH: 0.45
G1 F1574
G1 X179.05 Y153.698 E.05181
G1 X176.302 Y150.95 E.12363
G1 X179.05 Y150.95 E.08742
G1 X160.95 Y169.05 E.81442
G1 X160.95 Y166.302 E.08742
G1 X163.698 Y169.05 E.12363
G1 X168.626 Y169.05 E.15681
G1 X179.05 Y158.626 E.46903
G1 X179.05 Y161.374 E.08742
G1 X168.626 Y150.95 E.46902
G1 X171.374 Y150.95 E.08742
G1 X160.95 Y161.374 E.46902
G1 X160.95 Y158.626 E.08742
G1 X171.374 Y169.05 E.46902
G1 X176.302 Y169.05 E.15681
G1 X179.05 Y166.302 E.12363
G1 X179.05 Y169.05 E.08742
G1 X160.95 Y150.95 E.81442
G1 X163.698 Y150.95 E.08742
G1 X160.95 Y153.698 E.12363
G1 X160.95 Y155.326 E.05181
; CHANGE_LAYER
; Z_HEIGHT: 15.4
; LAYER_HEIGHT: 0.2
; WIPE_START
G1 F14739.13
G1 X160.95 Y154.326 E-.38
; WIPE_END
G1 E-.02 F1800
; layer num/total_layer_count: 77/100
; update layer progress
M73 L77
M991 S0 P76 ;notify layer change
G17
G3 Z15.6 I1.217 J0 P1  F60000
;========Date 20250611========
; SKIPPABLE_START
; SKIPTYPE: timelapse
M622.1 S1 ; for prev firware, default turned on

M1002 judge_flag timelapse_record_flag
M622 J1

M400

 ; timelapse without wipe tower
    M971 S11 C10 O0
    M1004 S5 P1  ; external shutter

M623

; SKIPPABLE_END

; OBJECT_ID: 15
G1 X179.398 Y169.398
G1 Z15.4
G1 E.4 F1800
; FEATURE: Inner wall
G1 F1576
G1 X160.602 Y169.398 E.59805
G1 X160.602 Y150.602 E.59805
G1 X179.398 Y150.602 E.59805
G1 X179.398 Y169.338 E.59614
G1 X179.79 Y169.79 F60000
; FEATURE: Outer wall
; LINE_WIDTH: 0.42
G1 F1576
M204 S5000
G1 X160.21 Y169.79 E.57708
G1 X160.21 Y150.21 E.57708
G1 X179.79 Y150.21 E.57708
G1 X179.79 Y169.73 E.57531
; WIPE_START
G1 F12000
M204 S10000
G1 X178.79 Y169.733 E-.38
; WIPE_END
G1 E-.02 F1800
G17
G3 Z15.8 I.765 J-.947 P1  F60000
G1 X160.95 Y155.326 Z15.8
G1 Z15.4
G1 E.4 F1800
; FEATURE: Sparse infill
; LINE_WIDTH: 0.45
G1 F1576
G1 X160.95 Y153.698 E.05181
G1 X163.698 Y150.95 E.12363
G1 X160.95 Y150.95 E.08742
G1 X179.05 Y169.05 E.81442
G1 X179.05 Y166.302 E.08742
G1 X176.302 Y169.05 E.12363
G1 X171.374 Y169.05 E.15681
G1 X160.95 Y158.626 E.46902
G1 X160.95 Y161.374 E.08742
G1 X171.374 Y150.95 E.46902
G1 X168.626 Y150.95 E.08742
G1 X179.05 Y161.374 E.46902
G1 X179.05 Y158.626 E.08742
G1 X168.626 Y169.05 E.46903
G1 X163.698 Y169.05 E.15681
M73 P87 R5
G1 X160.95 Y166.302 E.12363
G1 X160.95 Y169.05 E.08742
G1 X179.05 Y150.95 E.81442
G1 X176.302 Y150.95 E.08742
G1 X179.05 Y153.698 E.12363
G1 X179.05 Y155.326 E.05181
; CHANGE_LAYER
; Z_HEIGHT: 15.6
; LAYER_HEIGHT: 0.200001
; WIPE_START
G1 F14739.13
G1 X179.05 Y154.326 E-.38
; WIPE_END
G1 E-.02 F1800
; layer num/total_layer_count: 78/100
; update layer progress
M73 L78
M991 S0 P77 ;notify layer change
G17
G3 Z15.8 I1.217 J0 P1  F60000
;========Date 20250611========
; SKIPPABLE_START
; SKIPTYPE: timelapse
M622.1 S1 ; for prev firware, default turned on

M1002 judge_flag timelapse_record_flag
M622 J1

M400

 ; timelapse without wipe tower
    M971 S11 C10 O0
    M1004 S5 P1  ; external shutter

M623

; SKIPPABLE_END

; OBJECT_ID: 15
G1 X179.398 Y169.398
G1 Z15.6
G1 E.4 F1800
; FEATURE: Inner wall
G1 F1574
G1 X160.602 Y169.398 E.59805
G1 X160.602 Y150.602 E.59805
G1 X179.398 Y150.602 E.59805
G1 X179.398 Y169.338 E.59614
G1 X179.79 Y169.79 F60000
; FEATURE: Outer wall
; LINE_WIDTH: 0.42
G1 F1574
M204 S5000
G1 X160.21 Y169.79 E.57708
G1 X160.21 Y150.21 E.57708
G1 X179.79 Y150.21 E.57708
G1 X179.79 Y169.73 E.57531
; WIPE_START
G1 F12000
M204 S10000
G1 X178.79 Y169.733 E-.38
; WIPE_END
G1 E-.02 F1800
G17
G3 Z16 I1.217 J.022 P1  F60000
G1 X179.05 Y155.326 Z16
G1 Z15.6
G1 E.4 F1800
; FEATURE: Sparse infill
; LINE_WIDTH: 0.45
G1 F1574
M73 P87 R4
G1 X179.05 Y153.698 E.05181
G1 X176.302 Y150.95 E.12363
G1 X179.05 Y150.95 E.08742
G1 X160.95 Y169.05 E.81442
G1 X160.95 Y166.302 E.08742
G1 X163.698 Y169.05 E.12363
G1 X168.626 Y169.05 E.15681
G1 X179.05 Y158.626 E.46903
G1 X179.05 Y161.374 E.08742
G1 X168.626 Y150.95 E.46902
G1 X171.374 Y150.95 E.08742
G1 X160.95 Y161.374 E.46902
G1 X160.95 Y158.626 E.08742
G1 X171.374 Y169.05 E.46902
G1 X176.302 Y169.05 E.15681
G1 X179.05 Y166.302 E.12363
G1 X179.05 Y169.05 E.08742
G1 X160.95 Y150.95 E.81442
G1 X163.698 Y150.95 E.08742
G1 X160.95 Y153.698 E.12363
G1 X160.95 Y155.326 E.05181
; CHANGE_LAYER
; Z_HEIGHT: 15.8
; LAYER_HEIGHT: 0.2
; WIPE_START
G1 F14739.13
G1 X160.95 Y154.326 E-.38
; WIPE_END
G1 E-.02 F1800
; layer num/total_layer_count: 79/100
; update layer progress
M73 L79
M991 S0 P78 ;notify layer change
G17
G3 Z16 I1.217 J0 P1  F60000
;========Date 20250611========
; SKIPPABLE_START
; SKIPTYPE: timelapse
M622.1 S1 ; for prev firware, default turned on

M1002 judge_flag timelapse_record_flag
M622 J1

M400

 ; timelapse without wipe tower
    M971 S11 C10 O0
    M1004 S5 P1  ; external shutter

M623

; SKIPPABLE_END

; OBJECT_ID: 15
G1 X179.398 Y169.398
G1 Z15.8
G1 E.4 F1800
; FEATURE: Inner wall
G1 F1576
G1 X160.602 Y169.398 E.59805
G1 X160.602 Y150.602 E.59805
G1 X179.398 Y150.602 E.59805
G1 X179.398 Y169.338 E.59614
G1 X179.79 Y169.79 F60000
; FEATURE: Outer wall
; LINE_WIDTH: 0.42
G1 F1576
M204 S5000
G1 X160.21 Y169.79 E.57708
G1 X160.21 Y150.21 E.57708
G1 X179.79 Y150.21 E.57708
G1 X179.79 Y169.73 E.57531
; WIPE_START
G1 F12000
M204 S10000
G1 X178.79 Y169.733 E-.38
; WIPE_END
G1 E-.02 F1800
G17
G3 Z16.2 I.765 J-.947 P1  F60000
G1 X160.95 Y155.326 Z16.2
G1 Z15.8
G1 E.4 F1800
; FEATURE: Sparse infill
; LINE_WIDTH: 0.45
G1 F1576
G1 X160.95 Y153.698 E.05181
G1 X163.698 Y150.95 E.12363
G1 X160.95 Y150.95 E.08742
G1 X179.05 Y169.05 E.81442
G1 X179.05 Y166.302 E.08742
G1 X176.302 Y169.05 E.12363
G1 X171.374 Y169.05 E.15681
G1 X160.95 Y158.626 E.46902
G1 X160.95 Y161.374 E.08742
G1 X171.374 Y150.95 E.46902
G1 X168.626 Y150.95 E.08742
G1 X179.05 Y161.374 E.46902
G1 X179.05 Y158.626 E.08742
M73 P88 R4
G1 X168.626 Y169.05 E.46903
G1 X163.698 Y169.05 E.15681
G1 X160.95 Y166.302 E.12363
G1 X160.95 Y169.05 E.08742
G1 X179.05 Y150.95 E.81442
G1 X176.302 Y150.95 E.08742
G1 X179.05 Y153.698 E.12363
G1 X179.05 Y155.326 E.05181
; CHANGE_LAYER
; Z_HEIGHT: 16
; LAYER_HEIGHT: 0.2
; WIPE_START
G1 F14739.13
G1 X179.05 Y154.326 E-.38
; WIPE_END
G1 E-.02 F1800
; layer num/total_layer_count: 80/100
; update layer progress
M73 L80
M991 S0 P79 ;notify layer change
G17
G3 Z16.2 I1.217 J0 P1  F60000
;========Date 20250611========
; SKIPPABLE_START
; SKIPTYPE: timelapse
M622.1 S1 ; for prev firware, default turned on

M1002 judge_flag timelapse_record_flag
M622 J1

M400

 ; timelapse without wipe tower
    M971 S11 C10 O0
    M1004 S5 P1  ; external shutter

M623

; SKIPPABLE_END

; OBJECT_ID: 15
G1 X179.398 Y169.398
G1 Z16
G1 E.4 F1800
; FEATURE: Inner wall
G1 F1574
G1 X160.602 Y169.398 E.59805
G1 X160.602 Y150.602 E.59805
G1 X179.398 Y150.602 E.59805
G1 X179.398 Y169.338 E.59614
G1 X179.79 Y169.79 F60000
; FEATURE: Outer wall
; LINE_WIDTH: 0.42
G1 F1574
M204 S5000
G1 X160.21 Y169.79 E.57708
G1 X160.21 Y150.21 E.57708
G1 X179.79 Y150.21 E.57708
G1 X179.79 Y169.73 E.57531
; WIPE_START
G1 F12000
M204 S10000
G1 X178.79 Y169.733 E-.38
; WIPE_END
G1 E-.02 F1800
G17
G3 Z16.4 I1.217 J.022 P1  F60000
G1 X179.05 Y155.326 Z16.4
G1 Z16
G1 E.4 F1800
; FEATURE: Sparse infill
; LINE_WIDTH: 0.45
G1 F1574
G1 X179.05 Y153.698 E.05181
G1 X176.302 Y150.95 E.12363
G1 X179.05 Y150.95 E.08742
G1 X160.95 Y169.05 E.81442
G1 X160.95 Y166.302 E.08742
G1 X163.698 Y169.05 E.12363
G1 X168.626 Y169.05 E.15681
G1 X179.05 Y158.626 E.46903
G1 X179.05 Y161.374 E.08742
G1 X168.626 Y150.95 E.46902
G1 X171.374 Y150.95 E.08742
G1 X160.95 Y161.374 E.46902
G1 X160.95 Y158.626 E.08742
G1 X171.374 Y169.05 E.46902
G1 X176.302 Y169.05 E.15681
G1 X179.05 Y166.302 E.12363
G1 X179.05 Y169.05 E.08742
G1 X160.95 Y150.95 E.81442
G1 X163.698 Y150.95 E.08742
G1 X160.95 Y153.698 E.12363
G1 X160.95 Y155.326 E.05181
; CHANGE_LAYER
; Z_HEIGHT: 16.2
; LAYER_HEIGHT: 0.200001
; WIPE_START
G1 F14739.13
G1 X160.95 Y154.326 E-.38
; WIPE_END
G1 E-.02 F1800
; layer num/total_layer_count: 81/100
; update layer progress
M73 L81
M991 S0 P80 ;notify layer change
G17
G3 Z16.4 I1.217 J0 P1  F60000
;========Date 20250611========
; SKIPPABLE_START
; SKIPTYPE: timelapse
M622.1 S1 ; for prev firware, default turned on

M1002 judge_flag timelapse_record_flag
M622 J1

M400

 ; timelapse without wipe tower
    M971 S11 C10 O0
    M1004 S5 P1  ; external shutter

M623

; SKIPPABLE_END

; OBJECT_ID: 15
G1 X179.398 Y169.398
G1 Z16.2
G1 E.4 F1800
; FEATURE: Inner wall
G1 F1576
G1 X160.602 Y169.398 E.59805
G1 X160.602 Y150.602 E.59805
G1 X179.398 Y150.602 E.59805
G1 X179.398 Y169.338 E.59614
G1 X179.79 Y169.79 F60000
; FEATURE: Outer wall
; LINE_WIDTH: 0.42
G1 F1576
M204 S5000
G1 X160.21 Y169.79 E.57708
G1 X160.21 Y150.21 E.57708
G1 X179.79 Y150.21 E.57708
G1 X179.79 Y169.73 E.57531
; WIPE_START
G1 F12000
M204 S10000
G1 X178.79 Y169.733 E-.38
; WIPE_END
G1 E-.02 F1800
G17
G3 Z16.6 I.765 J-.947 P1  F60000
G1 X160.95 Y155.326 Z16.6
G1 Z16.2
G1 E.4 F1800
; FEATURE: Sparse infill
; LINE_WIDTH: 0.45
G1 F1576
G1 X160.95 Y153.698 E.05181
G1 X163.698 Y150.95 E.12363
G1 X160.95 Y150.95 E.08742
G1 X179.05 Y169.05 E.81442
G1 X179.05 Y166.302 E.08742
G1 X176.302 Y169.05 E.12363
G1 X171.374 Y169.05 E.15681
G1 X160.95 Y158.626 E.46902
G1 X160.95 Y161.374 E.08742
G1 X171.374 Y150.95 E.46902
M73 P89 R4
G1 X168.626 Y150.95 E.08742
G1 X179.05 Y161.374 E.46902
G1 X179.05 Y158.626 E.08742
G1 X168.626 Y169.05 E.46903
G1 X163.698 Y169.05 E.15681
G1 X160.95 Y166.302 E.12363
G1 X160.95 Y169.05 E.08742
G1 X179.05 Y150.95 E.81442
G1 X176.302 Y150.95 E.08742
G1 X179.05 Y153.698 E.12363
G1 X179.05 Y155.326 E.05181
; CHANGE_LAYER
; Z_HEIGHT: 16.4
; LAYER_HEIGHT: 0.199999
; WIPE_START
G1 F14739.13
G1 X179.05 Y154.326 E-.38
; WIPE_END
G1 E-.02 F1800
; layer num/total_layer_count: 82/100
; update layer progress
M73 L82
M991 S0 P81 ;notify layer change
G17
G3 Z16.6 I1.217 J0 P1  F60000
;========Date 20250611========
; SKIPPABLE_START
; SKIPTYPE: timelapse
M622.1 S1 ; for prev firware, default turned on

M1002 judge_flag timelapse_record_flag
M622 J1

M400

 ; timelapse without wipe tower
    M971 S11 C10 O0
    M1004 S5 P1  ; external shutter

M623

; SKIPPABLE_END

; OBJECT_ID: 15
G1 X179.398 Y169.398
G1 Z16.4
G1 E.4 F1800
; FEATURE: Inner wall
G1 F1574
G1 X160.602 Y169.398 E.59805
G1 X160.602 Y150.602 E.59805
G1 X179.398 Y150.602 E.59805
G1 X179.398 Y169.338 E.59614
G1 X179.79 Y169.79 F60000
; FEATURE: Outer wall
; LINE_WIDTH: 0.42
G1 F1574
M204 S5000
G1 X160.21 Y169.79 E.57708
G1 X160.21 Y150.21 E.57708
G1 X179.79 Y150.21 E.57708
G1 X179.79 Y169.73 E.57531
; WIPE_START
G1 F12000
M204 S10000
G1 X178.79 Y169.733 E-.38
; WIPE_END
G1 E-.02 F1800
G17
G3 Z16.8 I1.217 J.022 P1  F60000
G1 X179.05 Y155.326 Z16.8
G1 Z16.4
G1 E.4 F1800
; FEATURE: Sparse infill
; LINE_WIDTH: 0.45
G1 F1574
G1 X179.05 Y153.698 E.05181
G1 X176.302 Y150.95 E.12363
G1 X179.05 Y150.95 E.08742
G1 X160.95 Y169.05 E.81442
G1 X160.95 Y166.302 E.08742
G1 X163.698 Y169.05 E.12363
G1 X168.626 Y169.05 E.15681
G1 X179.05 Y158.626 E.46903
G1 X179.05 Y161.374 E.08742
G1 X168.626 Y150.95 E.46902
G1 X171.374 Y150.95 E.08742
G1 X160.95 Y161.374 E.46902
G1 X160.95 Y158.626 E.08742
G1 X171.374 Y169.05 E.46902
G1 X176.302 Y169.05 E.15681
G1 X179.05 Y166.302 E.12363
G1 X179.05 Y169.05 E.08742
G1 X160.95 Y150.95 E.81442
G1 X163.698 Y150.95 E.08742
G1 X160.95 Y153.698 E.12363
G1 X160.95 Y155.326 E.05181
; CHANGE_LAYER
; Z_HEIGHT: 16.6
; LAYER_HEIGHT: 0.200001
; WIPE_START
G1 F14739.13
G1 X160.95 Y154.326 E-.38
; WIPE_END
G1 E-.02 F1800
; layer num/total_layer_count: 83/100
; update layer progress
M73 L83
M991 S0 P82 ;notify layer change
G17
G3 Z16.8 I1.217 J0 P1  F60000
;========Date 20250611========
; SKIPPABLE_START
; SKIPTYPE: timelapse
M622.1 S1 ; for prev firware, default turned on

M1002 judge_flag timelapse_record_flag
M622 J1

M400

 ; timelapse without wipe tower
    M971 S11 C10 O0
    M1004 S5 P1  ; external shutter

M623

; SKIPPABLE_END

; OBJECT_ID: 15
G1 X179.398 Y169.398
G1 Z16.6
G1 E.4 F1800
; FEATURE: Inner wall
G1 F1576
G1 X160.602 Y169.398 E.59805
G1 X160.602 Y150.602 E.59805
G1 X179.398 Y150.602 E.59805
G1 X179.398 Y169.338 E.59614
G1 X179.79 Y169.79 F60000
; FEATURE: Outer wall
; LINE_WIDTH: 0.42
G1 F1576
M204 S5000
G1 X160.21 Y169.79 E.57708
G1 X160.21 Y150.21 E.57708
G1 X179.79 Y150.21 E.57708
G1 X179.79 Y169.73 E.57531
; WIPE_START
G1 F12000
M204 S10000
M73 P89 R3
G1 X178.79 Y169.733 E-.38
; WIPE_END
G1 E-.02 F1800
G17
G3 Z17 I.765 J-.947 P1  F60000
G1 X160.95 Y155.326 Z17
G1 Z16.6
G1 E.4 F1800
; FEATURE: Sparse infill
; LINE_WIDTH: 0.45
G1 F1576
G1 X160.95 Y153.698 E.05181
G1 X163.698 Y150.95 E.12363
G1 X160.95 Y150.95 E.08742
G1 X179.05 Y169.05 E.81442
G1 X179.05 Y166.302 E.08742
G1 X176.302 Y169.05 E.12363
G1 X171.374 Y169.05 E.15681
M73 P90 R3
G1 X160.95 Y158.626 E.46902
G1 X160.95 Y161.374 E.08742
G1 X171.374 Y150.95 E.46902
G1 X168.626 Y150.95 E.08742
G1 X179.05 Y161.374 E.46902
G1 X179.05 Y158.626 E.08742
G1 X168.626 Y169.05 E.46903
G1 X163.698 Y169.05 E.15681
G1 X160.95 Y166.302 E.12363
G1 X160.95 Y169.05 E.08742
G1 X179.05 Y150.95 E.81442
G1 X176.302 Y150.95 E.08742
G1 X179.05 Y153.698 E.12363
G1 X179.05 Y155.326 E.05181
; CHANGE_LAYER
; Z_HEIGHT: 16.8
; LAYER_HEIGHT: 0.199999
; WIPE_START
G1 F14739.13
G1 X179.05 Y154.326 E-.38
; WIPE_END
G1 E-.02 F1800
; layer num/total_layer_count: 84/100
; update layer progress
M73 L84
M991 S0 P83 ;notify layer change
G17
G3 Z17 I1.217 J0 P1  F60000
;========Date 20250611========
; SKIPPABLE_START
; SKIPTYPE: timelapse
M622.1 S1 ; for prev firware, default turned on

M1002 judge_flag timelapse_record_flag
M622 J1

M400

 ; timelapse without wipe tower
    M971 S11 C10 O0
    M1004 S5 P1  ; external shutter

M623

; SKIPPABLE_END

; OBJECT_ID: 15
G1 X179.398 Y169.398
G1 Z16.8
G1 E.4 F1800
; FEATURE: Inner wall
G1 F1574
G1 X160.602 Y169.398 E.59805
G1 X160.602 Y150.602 E.59805
G1 X179.398 Y150.602 E.59805
G1 X179.398 Y169.338 E.59614
G1 X179.79 Y169.79 F60000
; FEATURE: Outer wall
; LINE_WIDTH: 0.42
G1 F1574
M204 S5000
G1 X160.21 Y169.79 E.57708
G1 X160.21 Y150.21 E.57708
G1 X179.79 Y150.21 E.57708
G1 X179.79 Y169.73 E.57531
; WIPE_START
G1 F12000
M204 S10000
G1 X178.79 Y169.733 E-.38
; WIPE_END
G1 E-.02 F1800
G17
G3 Z17.2 I1.217 J.022 P1  F60000
G1 X179.05 Y155.326 Z17.2
G1 Z16.8
G1 E.4 F1800
; FEATURE: Sparse infill
; LINE_WIDTH: 0.45
G1 F1574
G1 X179.05 Y153.698 E.05181
G1 X176.302 Y150.95 E.12363
G1 X179.05 Y150.95 E.08742
G1 X160.95 Y169.05 E.81442
G1 X160.95 Y166.302 E.08742
G1 X163.698 Y169.05 E.12363
G1 X168.626 Y169.05 E.15681
G1 X179.05 Y158.626 E.46903
G1 X179.05 Y161.374 E.08742
G1 X168.626 Y150.95 E.46902
G1 X171.374 Y150.95 E.08742
G1 X160.95 Y161.374 E.46902
G1 X160.95 Y158.626 E.08742
G1 X171.374 Y169.05 E.46902
G1 X176.302 Y169.05 E.15681
G1 X179.05 Y166.302 E.12363
G1 X179.05 Y169.05 E.08742
G1 X160.95 Y150.95 E.81442
G1 X163.698 Y150.95 E.08742
G1 X160.95 Y153.698 E.12363
G1 X160.95 Y155.326 E.05181
; CHANGE_LAYER
; Z_HEIGHT: 17
; LAYER_HEIGHT: 0.200001
; WIPE_START
G1 F14739.13
G1 X160.95 Y154.326 E-.38
; WIPE_END
G1 E-.02 F1800
; layer num/total_layer_count: 85/100
; update layer progress
M73 L85
M991 S0 P84 ;notify layer change
G17
G3 Z17.2 I1.217 J0 P1  F60000
;========Date 20250611========
; SKIPPABLE_START
; SKIPTYPE: timelapse
M622.1 S1 ; for prev firware, default turned on

M1002 judge_flag timelapse_record_flag
M622 J1

M400

 ; timelapse without wipe tower
    M971 S11 C10 O0
    M1004 S5 P1  ; external shutter

M623

; SKIPPABLE_END

; OBJECT_ID: 15
G1 X179.398 Y169.398
G1 Z17
G1 E.4 F1800
; FEATURE: Inner wall
G1 F1576
G1 X160.602 Y169.398 E.59805
G1 X160.602 Y150.602 E.59805
G1 X179.398 Y150.602 E.59805
G1 X179.398 Y169.338 E.59614
G1 X179.79 Y169.79 F60000
; FEATURE: Outer wall
; LINE_WIDTH: 0.42
G1 F1576
M204 S5000
G1 X160.21 Y169.79 E.57708
G1 X160.21 Y150.21 E.57708
G1 X179.79 Y150.21 E.57708
G1 X179.79 Y169.73 E.57531
; WIPE_START
G1 F12000
M204 S10000
G1 X178.79 Y169.733 E-.38
; WIPE_END
G1 E-.02 F1800
G17
M73 P91 R3
G3 Z17.4 I.765 J-.947 P1  F60000
G1 X160.95 Y155.326 Z17.4
G1 Z17
G1 E.4 F1800
; FEATURE: Sparse infill
; LINE_WIDTH: 0.45
G1 F1576
G1 X160.95 Y153.698 E.05181
G1 X163.698 Y150.95 E.12363
G1 X160.95 Y150.95 E.08742
G1 X179.05 Y169.05 E.81442
G1 X179.05 Y166.302 E.08742
G1 X176.302 Y169.05 E.12363
G1 X171.374 Y169.05 E.15681
G1 X160.95 Y158.626 E.46902
G1 X160.95 Y161.374 E.08742
G1 X171.374 Y150.95 E.46902
G1 X168.626 Y150.95 E.08742
G1 X179.05 Y161.374 E.46902
G1 X179.05 Y158.626 E.08742
G1 X168.626 Y169.05 E.46903
G1 X163.698 Y169.05 E.15681
G1 X160.95 Y166.302 E.12363
G1 X160.95 Y169.05 E.08742
G1 X179.05 Y150.95 E.81442
G1 X176.302 Y150.95 E.08742
G1 X179.05 Y153.698 E.12363
G1 X179.05 Y155.326 E.05181
; CHANGE_LAYER
; Z_HEIGHT: 17.2
; LAYER_HEIGHT: 0.200001
; WIPE_START
G1 F14739.13
G1 X179.05 Y154.326 E-.38
; WIPE_END
G1 E-.02 F1800
; layer num/total_layer_count: 86/100
; update layer progress
M73 L86
M991 S0 P85 ;notify layer change
G17
G3 Z17.4 I1.217 J0 P1  F60000
;========Date 20250611========
; SKIPPABLE_START
; SKIPTYPE: timelapse
M622.1 S1 ; for prev firware, default turned on

M1002 judge_flag timelapse_record_flag
M622 J1

M400

 ; timelapse without wipe tower
    M971 S11 C10 O0
    M1004 S5 P1  ; external shutter

M623

; SKIPPABLE_END

; OBJECT_ID: 15
G1 X179.398 Y169.398
G1 Z17.2
G1 E.4 F1800
; FEATURE: Inner wall
G1 F1574
G1 X160.602 Y169.398 E.59805
G1 X160.602 Y150.602 E.59805
G1 X179.398 Y150.602 E.59805
G1 X179.398 Y169.338 E.59614
G1 X179.79 Y169.79 F60000
; FEATURE: Outer wall
; LINE_WIDTH: 0.42
G1 F1574
M204 S5000
G1 X160.21 Y169.79 E.57708
G1 X160.21 Y150.21 E.57708
G1 X179.79 Y150.21 E.57708
G1 X179.79 Y169.73 E.57531
; WIPE_START
G1 F12000
M204 S10000
G1 X178.79 Y169.733 E-.38
; WIPE_END
G1 E-.02 F1800
G17
G3 Z17.6 I1.217 J.022 P1  F60000
G1 X179.05 Y155.326 Z17.6
G1 Z17.2
G1 E.4 F1800
; FEATURE: Sparse infill
; LINE_WIDTH: 0.45
G1 F1574
G1 X179.05 Y153.698 E.05181
G1 X176.302 Y150.95 E.12363
G1 X179.05 Y150.95 E.08742
G1 X160.95 Y169.05 E.81442
G1 X160.95 Y166.302 E.08742
G1 X163.698 Y169.05 E.12363
G1 X168.626 Y169.05 E.15681
G1 X179.05 Y158.626 E.46903
G1 X179.05 Y161.374 E.08742
G1 X168.626 Y150.95 E.46902
G1 X171.374 Y150.95 E.08742
G1 X160.95 Y161.374 E.46902
G1 X160.95 Y158.626 E.08742
G1 X171.374 Y169.05 E.46902
G1 X176.302 Y169.05 E.15681
G1 X179.05 Y166.302 E.12363
G1 X179.05 Y169.05 E.08742
G1 X160.95 Y150.95 E.81442
G1 X163.698 Y150.95 E.08742
G1 X160.95 Y153.698 E.12363
G1 X160.95 Y155.326 E.05181
; CHANGE_LAYER
; Z_HEIGHT: 17.4
; LAYER_HEIGHT: 0.199999
; WIPE_START
G1 F14739.13
G1 X160.95 Y154.326 E-.38
; WIPE_END
G1 E-.02 F1800
; layer num/total_layer_count: 87/100
; update layer progress
M73 L87
M991 S0 P86 ;notify layer change
G17
G3 Z17.6 I1.217 J0 P1  F60000
;========Date 20250611========
; SKIPPABLE_START
; SKIPTYPE: timelapse
M622.1 S1 ; for prev firware, default turned on

M1002 judge_flag timelapse_record_flag
M622 J1

M400

 ; timelapse without wipe tower
    M971 S11 C10 O0
    M1004 S5 P1  ; external shutter

M623

; SKIPPABLE_END

; OBJECT_ID: 15
G1 X179.398 Y169.398
G1 Z17.4
G1 E.4 F1800
; FEATURE: Inner wall
G1 F1576
G1 X160.602 Y169.398 E.59805
G1 X160.602 Y150.602 E.59805
G1 X179.398 Y150.602 E.59805
G1 X179.398 Y169.338 E.59614
G1 X179.79 Y169.79 F60000
; FEATURE: Outer wall
; LINE_WIDTH: 0.42
G1 F1576
M204 S5000
G1 X160.21 Y169.79 E.57708
G1 X160.21 Y150.21 E.57708
G1 X179.79 Y150.21 E.57708
G1 X179.79 Y169.73 E.57531
; WIPE_START
G1 F12000
M204 S10000
G1 X178.79 Y169.733 E-.38
; WIPE_END
M73 P92 R3
G1 E-.02 F1800
G17
G3 Z17.8 I.765 J-.947 P1  F60000
G1 X160.95 Y155.326 Z17.8
G1 Z17.4
G1 E.4 F1800
; FEATURE: Sparse infill
; LINE_WIDTH: 0.45
G1 F1576
G1 X160.95 Y153.698 E.05181
G1 X163.698 Y150.95 E.12363
G1 X160.95 Y150.95 E.08742
G1 X179.05 Y169.05 E.81442
G1 X179.05 Y166.302 E.08742
G1 X176.302 Y169.05 E.12363
G1 X171.374 Y169.05 E.15681
G1 X160.95 Y158.626 E.46902
G1 X160.95 Y161.374 E.08742
G1 X171.374 Y150.95 E.46902
G1 X168.626 Y150.95 E.08742
G1 X179.05 Y161.374 E.46902
G1 X179.05 Y158.626 E.08742
G1 X168.626 Y169.05 E.46903
G1 X163.698 Y169.05 E.15681
G1 X160.95 Y166.302 E.12363
G1 X160.95 Y169.05 E.08742
G1 X179.05 Y150.95 E.81442
G1 X176.302 Y150.95 E.08742
G1 X179.05 Y153.698 E.12363
G1 X179.05 Y155.326 E.05181
; CHANGE_LAYER
; Z_HEIGHT: 17.6
; LAYER_HEIGHT: 0.200001
; WIPE_START
G1 F14739.13
G1 X179.05 Y154.326 E-.38
; WIPE_END
G1 E-.02 F1800
; layer num/total_layer_count: 88/100
; update layer progress
M73 L88
M991 S0 P87 ;notify layer change
G17
G3 Z17.8 I1.217 J0 P1  F60000
;========Date 20250611========
; SKIPPABLE_START
; SKIPTYPE: timelapse
M622.1 S1 ; for prev firware, default turned on

M1002 judge_flag timelapse_record_flag
M622 J1

M400

 ; timelapse without wipe tower
    M971 S11 C10 O0
    M1004 S5 P1  ; external shutter

M623

; SKIPPABLE_END

; OBJECT_ID: 15
G1 X179.398 Y169.398
G1 Z17.6
G1 E.4 F1800
; FEATURE: Inner wall
G1 F1574
G1 X160.602 Y169.398 E.59805
G1 X160.602 Y150.602 E.59805
G1 X179.398 Y150.602 E.59805
G1 X179.398 Y169.338 E.59614
G1 X179.79 Y169.79 F60000
; FEATURE: Outer wall
; LINE_WIDTH: 0.42
G1 F1574
M204 S5000
G1 X160.21 Y169.79 E.57708
M73 P92 R2
G1 X160.21 Y150.21 E.57708
G1 X179.79 Y150.21 E.57708
G1 X179.79 Y169.73 E.57531
; WIPE_START
G1 F12000
M204 S10000
G1 X178.79 Y169.733 E-.38
; WIPE_END
G1 E-.02 F1800
G17
G3 Z18 I1.217 J.022 P1  F60000
G1 X179.05 Y155.326 Z18
G1 Z17.6
G1 E.4 F1800
; FEATURE: Sparse infill
; LINE_WIDTH: 0.45
G1 F1574
G1 X179.05 Y153.698 E.05181
G1 X176.302 Y150.95 E.12363
G1 X179.05 Y150.95 E.08742
G1 X160.95 Y169.05 E.81442
G1 X160.95 Y166.302 E.08742
G1 X163.698 Y169.05 E.12363
G1 X168.626 Y169.05 E.15681
G1 X179.05 Y158.626 E.46903
G1 X179.05 Y161.374 E.08742
G1 X168.626 Y150.95 E.46902
G1 X171.374 Y150.95 E.08742
G1 X160.95 Y161.374 E.46902
G1 X160.95 Y158.626 E.08742
G1 X171.374 Y169.05 E.46902
G1 X176.302 Y169.05 E.15681
G1 X179.05 Y166.302 E.12363
G1 X179.05 Y169.05 E.08742
G1 X160.95 Y150.95 E.81442
G1 X163.698 Y150.95 E.08742
G1 X160.95 Y153.698 E.12363
G1 X160.95 Y155.326 E.05181
; CHANGE_LAYER
; Z_HEIGHT: 17.8
; LAYER_HEIGHT: 0.199999
; WIPE_START
G1 F14739.13
G1 X160.95 Y154.326 E-.38
; WIPE_END
G1 E-.02 F1800
; layer num/total_layer_count: 89/100
; update layer progress
M73 L89
M991 S0 P88 ;notify layer change
G17
G3 Z18 I1.217 J0 P1  F60000
;========Date 20250611========
; SKIPPABLE_START
; SKIPTYPE: timelapse
M622.1 S1 ; for prev firware, default turned on

M1002 judge_flag timelapse_record_flag
M622 J1

M400

 ; timelapse without wipe tower
    M971 S11 C10 O0
    M1004 S5 P1  ; external shutter

M623

; SKIPPABLE_END

; OBJECT_ID: 15
G1 X179.398 Y169.398
G1 Z17.8
G1 E.4 F1800
; FEATURE: Inner wall
G1 F1576
G1 X160.602 Y169.398 E.59805
G1 X160.602 Y150.602 E.59805
G1 X179.398 Y150.602 E.59805
G1 X179.398 Y169.338 E.59614
G1 X179.79 Y169.79 F60000
; FEATURE: Outer wall
; LINE_WIDTH: 0.42
G1 F1576
M204 S5000
G1 X160.21 Y169.79 E.57708
G1 X160.21 Y150.21 E.57708
G1 X179.79 Y150.21 E.57708
G1 X179.79 Y169.73 E.57531
; WIPE_START
M73 P93 R2
G1 F12000
M204 S10000
G1 X178.79 Y169.733 E-.38
; WIPE_END
G1 E-.02 F1800
G17
G3 Z18.2 I.765 J-.947 P1  F60000
G1 X160.95 Y155.326 Z18.2
G1 Z17.8
G1 E.4 F1800
; FEATURE: Sparse infill
; LINE_WIDTH: 0.45
G1 F1576
G1 X160.95 Y153.698 E.05181
G1 X163.698 Y150.95 E.12363
G1 X160.95 Y150.95 E.08742
G1 X179.05 Y169.05 E.81442
G1 X179.05 Y166.302 E.08742
G1 X176.302 Y169.05 E.12363
G1 X171.374 Y169.05 E.15681
G1 X160.95 Y158.626 E.46902
G1 X160.95 Y161.374 E.08742
G1 X171.374 Y150.95 E.46902
G1 X168.626 Y150.95 E.08742
G1 X179.05 Y161.374 E.46902
G1 X179.05 Y158.626 E.08742
G1 X168.626 Y169.05 E.46903
G1 X163.698 Y169.05 E.15681
G1 X160.95 Y166.302 E.12363
G1 X160.95 Y169.05 E.08742
G1 X179.05 Y150.95 E.81442
G1 X176.302 Y150.95 E.08742
G1 X179.05 Y153.698 E.12363
G1 X179.05 Y155.326 E.05181
; CHANGE_LAYER
; Z_HEIGHT: 18
; LAYER_HEIGHT: 0.200001
; WIPE_START
G1 F14739.13
G1 X179.05 Y154.326 E-.38
; WIPE_END
G1 E-.02 F1800
; layer num/total_layer_count: 90/100
; update layer progress
M73 L90
M991 S0 P89 ;notify layer change
G17
G3 Z18.2 I1.217 J0 P1  F60000
;========Date 20250611========
; SKIPPABLE_START
; SKIPTYPE: timelapse
M622.1 S1 ; for prev firware, default turned on

M1002 judge_flag timelapse_record_flag
M622 J1

M400

 ; timelapse without wipe tower
    M971 S11 C10 O0
    M1004 S5 P1  ; external shutter

M623

; SKIPPABLE_END

; OBJECT_ID: 15
G1 X179.398 Y169.398
G1 Z18
G1 E.4 F1800
; FEATURE: Inner wall
G1 F1574
G1 X160.602 Y169.398 E.59805
G1 X160.602 Y150.602 E.59805
G1 X179.398 Y150.602 E.59805
G1 X179.398 Y169.338 E.59614
G1 X179.79 Y169.79 F60000
; FEATURE: Outer wall
; LINE_WIDTH: 0.42
G1 F1574
M204 S5000
G1 X160.21 Y169.79 E.57708
G1 X160.21 Y150.21 E.57708
G1 X179.79 Y150.21 E.57708
G1 X179.79 Y169.73 E.57531
; WIPE_START
G1 F12000
M204 S10000
G1 X178.79 Y169.733 E-.38
; WIPE_END
G1 E-.02 F1800
G17
G3 Z18.4 I1.217 J.022 P1  F60000
G1 X179.05 Y155.326 Z18.4
G1 Z18
G1 E.4 F1800
; FEATURE: Sparse infill
; LINE_WIDTH: 0.45
G1 F1574
G1 X179.05 Y153.698 E.05181
G1 X176.302 Y150.95 E.12363
G1 X179.05 Y150.95 E.08742
G1 X160.95 Y169.05 E.81442
G1 X160.95 Y166.302 E.08742
G1 X163.698 Y169.05 E.12363
G1 X168.626 Y169.05 E.15681
G1 X179.05 Y158.626 E.46903
G1 X179.05 Y161.374 E.08742
G1 X168.626 Y150.95 E.46902
G1 X171.374 Y150.95 E.08742
G1 X160.95 Y161.374 E.46902
G1 X160.95 Y158.626 E.08742
G1 X171.374 Y169.05 E.46902
G1 X176.302 Y169.05 E.15681
G1 X179.05 Y166.302 E.12363
G1 X179.05 Y169.05 E.08742
G1 X160.95 Y150.95 E.81442
G1 X163.698 Y150.95 E.08742
G1 X160.95 Y153.698 E.12363
G1 X160.95 Y155.326 E.05181
; CHANGE_LAYER
; Z_HEIGHT: 18.2
; LAYER_HEIGHT: 0.200001
; WIPE_START
G1 F14739.13
G1 X160.95 Y154.326 E-.38
; WIPE_END
G1 E-.02 F1800
; layer num/total_layer_count: 91/100
; update layer progress
M73 L91
M991 S0 P90 ;notify layer change
G17
G3 Z18.4 I1.217 J0 P1  F60000
;========Date 20250611========
; SKIPPABLE_START
; SKIPTYPE: timelapse
M622.1 S1 ; for prev firware, default turned on

M1002 judge_flag timelapse_record_flag
M622 J1

M400

 ; timelapse without wipe tower
    M971 S11 C10 O0
    M1004 S5 P1  ; external shutter

M623

; SKIPPABLE_END

; OBJECT_ID: 15
G1 X179.398 Y169.398
G1 Z18.2
G1 E.4 F1800
; FEATURE: Inner wall
G1 F1576
G1 X160.602 Y169.398 E.59805
G1 X160.602 Y150.602 E.59805
G1 X179.398 Y150.602 E.59805
G1 X179.398 Y169.338 E.59614
G1 X179.79 Y169.79 F60000
; FEATURE: Outer wall
; LINE_WIDTH: 0.42
G1 F1576
M204 S5000
G1 X160.21 Y169.79 E.57708
M73 P94 R2
G1 X160.21 Y150.21 E.57708
G1 X179.79 Y150.21 E.57708
G1 X179.79 Y169.73 E.57531
; WIPE_START
G1 F12000
M204 S10000
G1 X178.79 Y169.733 E-.38
; WIPE_END
G1 E-.02 F1800
G17
G3 Z18.6 I.765 J-.947 P1  F60000
G1 X160.95 Y155.326 Z18.6
G1 Z18.2
G1 E.4 F1800
; FEATURE: Sparse infill
; LINE_WIDTH: 0.45
G1 F1576
G1 X160.95 Y153.698 E.05181
G1 X163.698 Y150.95 E.12363
G1 X160.95 Y150.95 E.08742
G1 X179.05 Y169.05 E.81442
G1 X179.05 Y166.302 E.08742
G1 X176.302 Y169.05 E.12363
G1 X171.374 Y169.05 E.15681
G1 X160.95 Y158.626 E.46902
G1 X160.95 Y161.374 E.08742
G1 X171.374 Y150.95 E.46902
G1 X168.626 Y150.95 E.08742
G1 X179.05 Y161.374 E.46902
G1 X179.05 Y158.626 E.08742
G1 X168.626 Y169.05 E.46903
G1 X163.698 Y169.05 E.15681
G1 X160.95 Y166.302 E.12363
G1 X160.95 Y169.05 E.08742
G1 X179.05 Y150.95 E.81442
G1 X176.302 Y150.95 E.08742
G1 X179.05 Y153.698 E.12363
G1 X179.05 Y155.326 E.05181
; CHANGE_LAYER
; Z_HEIGHT: 18.4
; LAYER_HEIGHT: 0.199999
; WIPE_START
G1 F14739.13
G1 X179.05 Y154.326 E-.38
; WIPE_END
G1 E-.02 F1800
; layer num/total_layer_count: 92/100
; update layer progress
M73 L92
M991 S0 P91 ;notify layer change
G17
G3 Z18.6 I1.217 J0 P1  F60000
;========Date 20250611========
; SKIPPABLE_START
; SKIPTYPE: timelapse
M622.1 S1 ; for prev firware, default turned on

M1002 judge_flag timelapse_record_flag
M622 J1

M400

 ; timelapse without wipe tower
    M971 S11 C10 O0
    M1004 S5 P1  ; external shutter

M623

; SKIPPABLE_END

; OBJECT_ID: 15
G1 X179.398 Y169.398
G1 Z18.4
G1 E.4 F1800
; FEATURE: Inner wall
G1 F1574
G1 X160.602 Y169.398 E.59805
G1 X160.602 Y150.602 E.59805
G1 X179.398 Y150.602 E.59805
G1 X179.398 Y169.338 E.59614
G1 X179.79 Y169.79 F60000
; FEATURE: Outer wall
; LINE_WIDTH: 0.42
G1 F1574
M204 S5000
G1 X160.21 Y169.79 E.57708
G1 X160.21 Y150.21 E.57708
G1 X179.79 Y150.21 E.57708
G1 X179.79 Y169.73 E.57531
; WIPE_START
G1 F12000
M204 S10000
G1 X178.79 Y169.733 E-.38
; WIPE_END
G1 E-.02 F1800
G17
G3 Z18.8 I1.217 J.022 P1  F60000
G1 X179.05 Y155.326 Z18.8
G1 Z18.4
G1 E.4 F1800
; FEATURE: Sparse infill
; LINE_WIDTH: 0.45
G1 F1574
G1 X179.05 Y153.698 E.05181
G1 X176.302 Y150.95 E.12363
G1 X179.05 Y150.95 E.08742
G1 X160.95 Y169.05 E.81442
G1 X160.95 Y166.302 E.08742
G1 X163.698 Y169.05 E.12363
G1 X168.626 Y169.05 E.15681
G1 X179.05 Y158.626 E.46903
G1 X179.05 Y161.374 E.08742
G1 X168.626 Y150.95 E.46902
G1 X171.374 Y150.95 E.08742
G1 X160.95 Y161.374 E.46902
G1 X160.95 Y158.626 E.08742
G1 X171.374 Y169.05 E.46902
G1 X176.302 Y169.05 E.15681
G1 X179.05 Y166.302 E.12363
G1 X179.05 Y169.05 E.08742
G1 X160.95 Y150.95 E.81442
G1 X163.698 Y150.95 E.08742
G1 X160.95 Y153.698 E.12363
G1 X160.95 Y155.326 E.05181
; CHANGE_LAYER
; Z_HEIGHT: 18.6
; LAYER_HEIGHT: 0.200001
; WIPE_START
G1 F14739.13
G1 X160.95 Y154.326 E-.38
; WIPE_END
G1 E-.02 F1800
; layer num/total_layer_count: 93/100
; update layer progress
M73 L93
M991 S0 P92 ;notify layer change
G17
G3 Z18.8 I1.217 J0 P1  F60000
;========Date 20250611========
; SKIPPABLE_START
; SKIPTYPE: timelapse
M622.1 S1 ; for prev firware, default turned on

M1002 judge_flag timelapse_record_flag
M622 J1

M400

 ; timelapse without wipe tower
    M971 S11 C10 O0
    M1004 S5 P1  ; external shutter

M623

; SKIPPABLE_END

; OBJECT_ID: 15
G1 X179.398 Y169.398
G1 Z18.6
G1 E.4 F1800
; FEATURE: Inner wall
G1 F1576
G1 X160.602 Y169.398 E.59805
G1 X160.602 Y150.602 E.59805
G1 X179.398 Y150.602 E.59805
G1 X179.398 Y169.338 E.59614
M73 P94 R1
G1 X179.79 Y169.79 F60000
; FEATURE: Outer wall
; LINE_WIDTH: 0.42
G1 F1576
M204 S5000
M73 P95 R1
G1 X160.21 Y169.79 E.57708
G1 X160.21 Y150.21 E.57708
G1 X179.79 Y150.21 E.57708
G1 X179.79 Y169.73 E.57531
; WIPE_START
G1 F12000
M204 S10000
G1 X178.79 Y169.733 E-.38
; WIPE_END
G1 E-.02 F1800
G17
G3 Z19 I.765 J-.947 P1  F60000
G1 X160.95 Y155.326 Z19
G1 Z18.6
G1 E.4 F1800
; FEATURE: Sparse infill
; LINE_WIDTH: 0.45
G1 F1576
G1 X160.95 Y153.698 E.05181
G1 X163.698 Y150.95 E.12363
G1 X160.95 Y150.95 E.08742
G1 X179.05 Y169.05 E.81442
G1 X179.05 Y166.302 E.08742
G1 X176.302 Y169.05 E.12363
G1 X171.374 Y169.05 E.15681
G1 X160.95 Y158.626 E.46902
G1 X160.95 Y161.374 E.08742
G1 X171.374 Y150.95 E.46902
G1 X168.626 Y150.95 E.08742
G1 X179.05 Y161.374 E.46902
G1 X179.05 Y158.626 E.08742
G1 X168.626 Y169.05 E.46903
G1 X163.698 Y169.05 E.15681
G1 X160.95 Y166.302 E.12363
G1 X160.95 Y169.05 E.08742
G1 X179.05 Y150.95 E.81442
G1 X176.302 Y150.95 E.08742
G1 X179.05 Y153.698 E.12363
G1 X179.05 Y155.326 E.05181
; CHANGE_LAYER
; Z_HEIGHT: 18.8
; LAYER_HEIGHT: 0.199999
; WIPE_START
G1 F14739.13
G1 X179.05 Y154.326 E-.38
; WIPE_END
G1 E-.02 F1800
; layer num/total_layer_count: 94/100
; update layer progress
M73 L94
M991 S0 P93 ;notify layer change
G17
G3 Z19 I1.217 J0 P1  F60000
;========Date 20250611========
; SKIPPABLE_START
; SKIPTYPE: timelapse
M622.1 S1 ; for prev firware, default turned on

M1002 judge_flag timelapse_record_flag
M622 J1

M400

 ; timelapse without wipe tower
    M971 S11 C10 O0
    M1004 S5 P1  ; external shutter

M623

; SKIPPABLE_END

; OBJECT_ID: 15
G1 X179.398 Y169.398
G1 Z18.8
G1 E.4 F1800
; FEATURE: Inner wall
G1 F1574
G1 X160.602 Y169.398 E.59805
G1 X160.602 Y150.602 E.59805
G1 X179.398 Y150.602 E.59805
G1 X179.398 Y169.338 E.59614
G1 X179.79 Y169.79 F60000
; FEATURE: Outer wall
; LINE_WIDTH: 0.42
G1 F1574
M204 S5000
G1 X160.21 Y169.79 E.57708
G1 X160.21 Y150.21 E.57708
G1 X179.79 Y150.21 E.57708
G1 X179.79 Y169.73 E.57531
; WIPE_START
G1 F12000
M204 S10000
G1 X178.79 Y169.733 E-.38
; WIPE_END
G1 E-.02 F1800
G17
G3 Z19.2 I1.217 J.022 P1  F60000
G1 X179.05 Y155.326 Z19.2
G1 Z18.8
G1 E.4 F1800
; FEATURE: Sparse infill
; LINE_WIDTH: 0.45
G1 F1574
G1 X179.05 Y153.698 E.05181
G1 X176.302 Y150.95 E.12363
G1 X179.05 Y150.95 E.08742
G1 X160.95 Y169.05 E.81442
G1 X160.95 Y166.302 E.08742
G1 X163.698 Y169.05 E.12363
G1 X168.626 Y169.05 E.15681
G1 X179.05 Y158.626 E.46903
G1 X179.05 Y161.374 E.08742
G1 X168.626 Y150.95 E.46902
G1 X171.374 Y150.95 E.08742
G1 X160.95 Y161.374 E.46902
G1 X160.95 Y158.626 E.08742
G1 X171.374 Y169.05 E.46902
G1 X176.302 Y169.05 E.15681
G1 X179.05 Y166.302 E.12363
G1 X179.05 Y169.05 E.08742
G1 X160.95 Y150.95 E.81442
G1 X163.698 Y150.95 E.08742
G1 X160.95 Y153.698 E.12363
G1 X160.95 Y155.326 E.05181
; CHANGE_LAYER
; Z_HEIGHT: 19
; LAYER_HEIGHT: 0.200001
; WIPE_START
G1 F14739.13
G1 X160.95 Y154.326 E-.38
; WIPE_END
G1 E-.02 F1800
; layer num/total_layer_count: 95/100
; update layer progress
M73 L95
M991 S0 P94 ;notify layer change
G17
G3 Z19.2 I1.217 J0 P1  F60000
;========Date 20250611========
; SKIPPABLE_START
; SKIPTYPE: timelapse
M622.1 S1 ; for prev firware, default turned on

M1002 judge_flag timelapse_record_flag
M622 J1

M400

 ; timelapse without wipe tower
    M971 S11 C10 O0
    M1004 S5 P1  ; external shutter

M623

; SKIPPABLE_END

; OBJECT_ID: 15
G1 X179.398 Y169.398
G1 Z19
G1 E.4 F1800
; FEATURE: Inner wall
G1 F1697
G1 X160.602 Y169.398 E.59805
G1 X160.602 Y150.602 E.59805
G1 X179.398 Y150.602 E.59805
G1 X179.398 Y169.338 E.59614
M73 P96 R1
G1 X179.79 Y169.79 F60000
; FEATURE: Outer wall
; LINE_WIDTH: 0.42
G1 F1697
M204 S5000
G1 X160.21 Y169.79 E.57708
G1 X160.21 Y150.21 E.57708
G1 X179.79 Y150.21 E.57708
G1 X179.79 Y169.73 E.57531
; WIPE_START
G1 F12000
M204 S10000
G1 X178.79 Y169.733 E-.38
; WIPE_END
G1 E-.02 F1800
G17
G3 Z19.4 I.206 J-1.199 P1  F60000
G1 X172.625 Y168.673 Z19.4
G1 Z19
G1 E.4 F1800
; FEATURE: Sparse infill
; LINE_WIDTH: 0.45
G1 F1697
G1 X170.997 Y168.673 E.05181
G1 X161.328 Y159.003 E.43508
G1 X161.328 Y160.997 E.06342
G1 X170.997 Y151.327 E.43508
G1 X169.003 Y151.327 E.06342
G1 X178.673 Y160.997 E.43508
G1 X178.673 Y159.003 E.06342
G1 X169.003 Y168.673 E.43508
G1 X163.321 Y168.673 E.18082
G1 X161.328 Y166.679 E.08968
G1 X161.328 Y168.672 E.06342
G1 X178.673 Y151.327 E.78048
G1 X176.679 Y151.327 E.06342
G1 X178.673 Y153.321 E.08968
G1 X178.673 Y154.949 E.05181
G1 X179.008 Y150.992 F60000
; Slow Down Start
; FEATURE: Floating vertical shell
; LINE_WIDTH: 0.399323
G1 F3000;_EXTRUDE_SET_SPEED
G1 X179.035 Y151.124 E.00375
G1 X179.035 Y168.876 E.49452
G1 X179.008 Y169.008 E.00375
G1 X178.876 Y169.035 E.00375
G1 X161.124 Y169.035 E.49452
G1 X160.992 Y169.008 E.00375
G1 X160.965 Y168.876 E.00375
G1 X160.965 Y151.124 E.49452
G1 X160.992 Y150.992 E.00375
G1 X161.124 Y150.965 E.00375
G1 X178.876 Y150.965 E.49452
G1 X178.949 Y150.98 E.00208
; Slow Down End
G1 X161.328 Y154.949 F60000
; FEATURE: Sparse infill
; LINE_WIDTH: 0.45
G1 F1697
G1 X161.328 Y153.321 E.05181
G1 X163.321 Y151.327 E.08968
G1 X161.328 Y151.327 E.06342
G1 X178.673 Y168.673 E.78048
G1 X176.679 Y168.673 E.06342
G1 X178.673 Y166.679 E.08969
G1 X178.673 Y165.051 E.05181
; CHANGE_LAYER
; Z_HEIGHT: 19.2
; LAYER_HEIGHT: 0.200001
; WIPE_START
G1 F14739.13
G1 X178.673 Y166.051 E-.38
; WIPE_END
G1 E-.02 F1800
; layer num/total_layer_count: 96/100
; update layer progress
M73 L96
M991 S0 P95 ;notify layer change
M106 S84.15
G17
G3 Z19.4 I1.217 J0 P1  F60000
;========Date 20250611========
; SKIPPABLE_START
; SKIPTYPE: timelapse
M622.1 S1 ; for prev firware, default turned on

M1002 judge_flag timelapse_record_flag
M622 J1

M400

 ; timelapse without wipe tower
    M971 S11 C10 O0
    M1004 S5 P1  ; external shutter

M623

; SKIPPABLE_END

; OBJECT_ID: 15
G1 X179.398 Y169.398
G1 Z19.2
G1 E.4 F1800
; FEATURE: Inner wall
G1 F14739.13
G1 X160.602 Y169.398 E.59805
G1 X160.602 Y150.602 E.59805
G1 X179.398 Y150.602 E.59805
G1 X179.398 Y169.338 E.59614
G1 X179.79 Y169.79 F60000
; FEATURE: Outer wall
; LINE_WIDTH: 0.42
G1 F12000
M204 S5000
G1 X160.21 Y169.79 E.57708
G1 X160.21 Y150.21 E.57708
G1 X179.79 Y150.21 E.57708
G1 X179.79 Y169.73 E.57531
; WIPE_START
M204 S10000
G1 X178.79 Y169.733 E-.38
; WIPE_END
G1 E-.02 F1800
G17
G3 Z19.6 I.887 J-.833 P1  F60000
G1 X178.318 Y169.231 Z19.6
G1 Z19.2
G1 E.4 F1800
; FEATURE: Bridge
; LINE_WIDTH: 0.40124
; LAYER_HEIGHT: 0.4
M106 S153
G1 F3000
G1 X179.028 Y168.521 E.0496
G1 X179.028 Y167.883 E.03153
G1 X177.883 Y169.028 E.08005
G1 X177.245 Y169.028 E.03153
G1 X179.028 Y167.245 E.12464
G1 X179.028 Y166.606 E.03153
G1 X176.606 Y169.028 E.16924
G1 X175.968 Y169.028 E.03153
G1 X179.028 Y165.968 E.21384
G1 X179.028 Y165.33 E.03153
G1 X175.33 Y169.028 E.25843
G1 X174.692 Y169.028 E.03153
G1 X179.028 Y164.692 E.30303
G1 X179.028 Y164.054 E.03153
G1 X174.054 Y169.028 E.34762
G1 X173.416 Y169.028 E.03153
G1 X179.028 Y163.416 E.39222
G1 X179.028 Y162.778 E.03153
G1 X172.778 Y169.028 E.43682
G1 X172.139 Y169.028 E.03153
G1 X179.028 Y162.139 E.48141
G1 X179.028 Y161.501 E.03153
G1 X171.501 Y169.028 E.52601
G1 X170.863 Y169.028 E.03153
G1 X179.028 Y160.863 E.57061
G1 X179.028 Y160.225 E.03153
G1 X170.225 Y169.028 E.6152
G1 X169.587 Y169.028 E.03153
G1 X179.028 Y159.587 E.6598
G1 X179.028 Y158.949 E.03153
G1 X168.949 Y169.028 E.7044
G1 X168.311 Y169.028 E.03153
G1 X179.028 Y158.311 E.74899
G1 X179.028 Y157.672 E.03153
G1 X167.672 Y169.028 E.79359
G1 X167.034 Y169.028 E.03153
G1 X179.028 Y157.034 E.83818
G1 X179.028 Y156.396 E.03153
G1 X166.396 Y169.028 E.88278
G1 X165.758 Y169.028 E.03153
G1 X179.028 Y155.758 E.92738
G1 X179.028 Y155.12 E.03153
G1 X165.12 Y169.028 E.97197
G1 X164.482 Y169.028 E.03153
G1 X179.028 Y154.482 E1.01657
G1 X179.028 Y153.843 E.03153
G1 X163.843 Y169.028 E1.06116
G1 X163.205 Y169.028 E.03153
G1 X179.028 Y153.205 E1.10576
G1 X179.028 Y152.567 E.03153
G1 X162.567 Y169.028 E1.15036
G1 X161.929 Y169.028 E.03153
G1 X179.028 Y151.929 E1.19495
G1 X179.028 Y151.291 E.03153
G1 X161.291 Y169.028 E1.23955
G1 X160.972 Y169.028 E.01577
G1 X160.972 Y168.709 E.01577
G1 X178.709 Y150.972 E1.23955
G1 X178.071 Y150.972 E.03153
G1 X160.972 Y168.071 E1.19495
G1 X160.972 Y167.433 E.03153
G1 X177.433 Y150.972 E1.15036
G1 X176.795 Y150.972 E.03153
G1 X160.972 Y166.795 E1.10576
G1 X160.972 Y166.157 E.03153
G1 X176.157 Y150.972 E1.06117
G1 X175.518 Y150.972 E.03153
G1 X160.972 Y165.518 E1.01657
G1 X160.972 Y164.88 E.03153
G1 X174.88 Y150.972 E.97197
G1 X174.242 Y150.972 E.03153
G1 X160.972 Y164.242 E.92738
G1 X160.972 Y163.604 E.03153
M73 P97 R1
G1 X173.604 Y150.972 E.88278
G1 X172.966 Y150.972 E.03153
G1 X160.972 Y162.966 E.83818
G1 X160.972 Y162.328 E.03153
G1 X172.328 Y150.972 E.79359
G1 X171.69 Y150.972 E.03153
G1 X160.972 Y161.689 E.74899
G1 X160.972 Y161.051 E.03153
G1 X171.051 Y150.972 E.7044
G1 X170.413 Y150.972 E.03153
G1 X160.972 Y160.413 E.6598
G1 X160.972 Y159.775 E.03153
G1 X169.775 Y150.972 E.6152
G1 X169.137 Y150.972 E.03153
G1 X160.972 Y159.137 E.57061
G1 X160.972 Y158.499 E.03153
G1 X168.499 Y150.972 E.52601
G1 X167.861 Y150.972 E.03153
G1 X160.972 Y157.861 E.48141
G1 X160.972 Y157.222 E.03153
G1 X167.222 Y150.972 E.43682
G1 X166.584 Y150.972 E.03153
G1 X160.972 Y156.584 E.39222
G1 X160.972 Y155.946 E.03153
G1 X165.946 Y150.972 E.34763
G1 X165.308 Y150.972 E.03153
G1 X160.972 Y155.308 E.30303
G1 X160.972 Y154.67 E.03153
G1 X164.67 Y150.972 E.25843
G1 X164.032 Y150.972 E.03153
G1 X160.972 Y154.032 E.21384
G1 X160.972 Y153.394 E.03153
G1 X163.394 Y150.972 E.16924
G1 X162.755 Y150.972 E.03153
G1 X160.972 Y152.755 E.12465
G1 X160.972 Y152.117 E.03153
G1 X162.117 Y150.972 E.08005
G1 X161.479 Y150.972 E.03153
G1 X160.769 Y151.682 E.0496
M106 S84.15
; CHANGE_LAYER
; Z_HEIGHT: 19.4
; LAYER_HEIGHT: 0.199999
; WIPE_START
G1 F3000
G1 X161.476 Y150.974 E-.38
; WIPE_END
G1 E-.02 F1800
; layer num/total_layer_count: 97/100
; update layer progress
M73 L97
M991 S0 P96 ;notify layer change
M106 S99.45
G17
G3 Z19.6 I1.217 J0 P1  F60000
;========Date 20250611========
; SKIPPABLE_START
; SKIPTYPE: timelapse
M622.1 S1 ; for prev firware, default turned on

M1002 judge_flag timelapse_record_flag
M622 J1

M400

 ; timelapse without wipe tower
    M971 S11 C10 O0
    M1004 S5 P1  ; external shutter

M623

; SKIPPABLE_END

; OBJECT_ID: 15
G1 X179.398 Y169.398
G1 Z19.4
G1 E.4 F1800
; FEATURE: Inner wall
; LINE_WIDTH: 0.45
G1 F5334
G1 X160.602 Y169.398 E.59805
G1 X160.602 Y150.602 E.59805
G1 X179.398 Y150.602 E.59805
G1 X179.398 Y169.338 E.59614
G1 X179.79 Y169.79 F60000
; FEATURE: Outer wall
; LINE_WIDTH: 0.42
G1 F5334
M204 S5000
G1 X160.21 Y169.79 E.57708
G1 X160.21 Y150.21 E.57708
G1 X179.79 Y150.21 E.57708
G1 X179.79 Y169.73 E.57531
; WIPE_START
G1 F12000
M204 S10000
G1 X178.79 Y169.733 E-.38
; WIPE_END
G1 E-.02 F1800
G17
G3 Z19.8 I1.217 J.03 P1  F60000
G1 X179.234 Y151.533 Z19.8
G1 Z19.4
G1 E.4 F1800
; FEATURE: Internal solid infill
; LINE_WIDTH: 0.42222
G1 F5334
G1 X178.637 Y150.935 E.02504
G1 X178.101 Y150.935 E.0159
G1 X179.065 Y151.899 E.04042
G1 X179.065 Y152.436 E.0159
G1 X177.564 Y150.935 E.06291
G1 X177.028 Y150.935 E.0159
G1 X179.065 Y152.972 E.0854
G1 X179.065 Y153.509 E.0159
G1 X176.491 Y150.935 E.10789
G1 X175.955 Y150.935 E.0159
G1 X179.065 Y154.045 E.13038
G1 X179.065 Y154.581 E.0159
G1 X175.419 Y150.935 E.15287
G1 X174.882 Y150.935 E.0159
G1 X179.065 Y155.118 E.17536
G1 X179.065 Y155.654 E.0159
G1 X174.346 Y150.935 E.19785
G1 X173.809 Y150.935 E.0159
G1 X179.065 Y156.191 E.22034
G1 X179.065 Y156.727 E.0159
G1 X173.273 Y150.935 E.24283
G1 X172.737 Y150.935 E.0159
G1 X179.065 Y157.263 E.26532
G1 X179.065 Y157.8 E.0159
G1 X172.2 Y150.935 E.28781
G1 X171.664 Y150.935 E.0159
G1 X179.065 Y158.336 E.3103
G1 X179.065 Y158.873 E.0159
G1 X171.127 Y150.935 E.33279
G1 X170.591 Y150.935 E.0159
G1 X179.065 Y159.409 E.35528
G1 X179.065 Y159.946 E.0159
G1 X170.054 Y150.935 E.37777
G1 X169.518 Y150.935 E.0159
G1 X179.065 Y160.482 E.40026
G1 X179.065 Y161.018 E.0159
G1 X168.982 Y150.935 E.42275
G1 X168.445 Y150.935 E.0159
G1 X179.065 Y161.555 E.44524
G1 X179.065 Y162.091 E.0159
G1 X167.909 Y150.935 E.46773
G1 X167.372 Y150.935 E.0159
G1 X179.065 Y162.628 E.49022
G1 X179.065 Y163.164 E.0159
G1 X166.836 Y150.935 E.51271
G1 X166.3 Y150.935 E.0159
G1 X179.065 Y163.7 E.5352
G1 X179.065 Y164.237 E.0159
G1 X165.763 Y150.935 E.55769
G1 X165.227 Y150.935 E.0159
G1 X179.065 Y164.773 E.58018
G1 X179.065 Y165.31 E.0159
G1 X164.69 Y150.935 E.60267
G1 X164.154 Y150.935 E.0159
G1 X179.065 Y165.846 E.62516
G1 X179.065 Y166.382 E.0159
G1 X163.618 Y150.935 E.64765
G1 X163.081 Y150.935 E.0159
G1 X179.065 Y166.919 E.67014
G1 X179.065 Y167.455 E.0159
G1 X162.545 Y150.935 E.69263
G1 X162.008 Y150.935 E.0159
M73 P97 R0
G1 X179.065 Y167.992 E.71512
G1 X179.065 Y168.528 E.0159
G1 X161.472 Y150.935 E.73761
G1 X160.936 Y150.935 E.0159
G1 X179.065 Y169.065 E.7601
G1 X178.528 Y169.065 E.0159
G1 X160.935 Y151.472 E.73762
G1 X160.935 Y152.008 E.0159
G1 X177.992 Y169.065 E.71513
G1 X177.456 Y169.065 E.0159
G1 X160.935 Y152.544 E.69264
G1 X160.935 Y153.081 E.0159
G1 X176.919 Y169.065 E.67015
G1 X176.383 Y169.065 E.0159
G1 X160.935 Y153.617 E.64766
G1 X160.935 Y154.154 E.0159
G1 X175.846 Y169.065 E.62517
G1 X175.31 Y169.065 E.0159
G1 X160.935 Y154.69 E.60268
G1 X160.935 Y155.226 E.0159
G1 X174.774 Y169.065 E.58019
G1 X174.237 Y169.065 E.0159
G1 X160.935 Y155.763 E.5577
G1 X160.935 Y156.299 E.0159
G1 X173.701 Y169.065 E.53521
G1 X173.164 Y169.065 E.0159
G1 X160.935 Y156.836 E.51272
G1 X160.935 Y157.372 E.0159
G1 X172.628 Y169.065 E.49023
G1 X172.092 Y169.065 E.0159
G1 X160.935 Y157.908 E.46774
G1 X160.935 Y158.445 E.0159
G1 X171.555 Y169.065 E.44525
G1 X171.019 Y169.065 E.0159
G1 X160.935 Y158.981 E.42276
G1 X160.935 Y159.518 E.0159
G1 X170.482 Y169.065 E.40027
G1 X169.946 Y169.065 E.0159
G1 X160.935 Y160.054 E.37778
G1 X160.935 Y160.591 E.0159
G1 X169.409 Y169.065 E.35529
G1 X168.873 Y169.065 E.0159
G1 X160.935 Y161.127 E.3328
G1 X160.935 Y161.663 E.0159
G1 X168.337 Y169.065 E.31031
G1 X167.8 Y169.065 E.0159
G1 X160.935 Y162.2 E.28782
G1 X160.935 Y162.736 E.0159
G1 X167.264 Y169.065 E.26533
G1 X166.727 Y169.065 E.0159
G1 X160.935 Y163.273 E.24284
G1 X160.935 Y163.809 E.0159
G1 X166.191 Y169.065 E.22035
G1 X165.655 Y169.065 E.0159
G1 X160.935 Y164.345 E.19786
G1 X160.935 Y164.882 E.0159
G1 X165.118 Y169.065 E.17537
G1 X164.582 Y169.065 E.0159
G1 X160.935 Y165.418 E.15288
G1 X160.935 Y165.955 E.0159
G1 X164.045 Y169.065 E.13039
G1 X163.509 Y169.065 E.0159
G1 X160.935 Y166.491 E.1079
G1 X160.935 Y167.027 E.0159
G1 X162.973 Y169.065 E.08541
G1 X162.436 Y169.065 E.0159
G1 X160.935 Y167.564 E.06292
G1 X160.935 Y168.1 E.0159
G1 X161.9 Y169.065 E.04043
G1 X161.363 Y169.065 E.0159
G1 X160.766 Y168.467 E.02506
; CHANGE_LAYER
; Z_HEIGHT: 19.6
; LAYER_HEIGHT: 0.200001
; WIPE_START
G1 F15000
G1 X161.363 Y169.065 E-.32117
G1 X161.518 Y169.065 E-.05883
; WIPE_END
G1 E-.02 F1800
; layer num/total_layer_count: 98/100
; update layer progress
M73 L98
M991 S0 P97 ;notify layer change
G17
G3 Z19.8 I1.217 J0 P1  F60000
;========Date 20250611========
; SKIPPABLE_START
; SKIPTYPE: timelapse
M622.1 S1 ; for prev firware, default turned on

M1002 judge_flag timelapse_record_flag
M622 J1

M400

 ; timelapse without wipe tower
    M971 S11 C10 O0
    M1004 S5 P1  ; external shutter

M623

; SKIPPABLE_END

; OBJECT_ID: 15
G1 X179.398 Y169.398
G1 Z19.6
G1 E.4 F1800
; FEATURE: Inner wall
; LINE_WIDTH: 0.45
G1 F5315
G1 X160.602 Y169.398 E.59805
G1 X160.602 Y150.602 E.59805
G1 X179.398 Y150.602 E.59805
G1 X179.398 Y169.338 E.59614
G1 X179.79 Y169.79 F60000
; FEATURE: Outer wall
; LINE_WIDTH: 0.42
G1 F5315
M204 S5000
G1 X160.21 Y169.79 E.57708
G1 X160.21 Y150.21 E.57708
G1 X179.79 Y150.21 E.57708
G1 X179.79 Y169.73 E.57531
; WIPE_START
G1 F12000
M204 S10000
G1 X178.79 Y169.733 E-.38
; WIPE_END
G1 E-.02 F1800
G17
G3 Z20 I1.022 J-.661 P1  F60000
G1 X178.467 Y169.234 Z20
G1 Z19.6
G1 E.4 F1800
; FEATURE: Internal solid infill
; LINE_WIDTH: 0.42222
G1 F5315
G1 X179.065 Y168.637 E.02504
G1 X179.065 Y168.101 E.0159
G1 X178.101 Y169.065 E.04042
G1 X177.564 Y169.065 E.0159
G1 X179.065 Y167.564 E.06291
G1 X179.065 Y167.028 E.0159
G1 X177.028 Y169.065 E.0854
G1 X176.491 Y169.065 E.0159
G1 X179.065 Y166.491 E.10789
G1 X179.065 Y165.955 E.0159
G1 X175.955 Y169.065 E.13038
G1 X175.419 Y169.065 E.0159
G1 X179.065 Y165.419 E.15287
G1 X179.065 Y164.882 E.0159
G1 X174.882 Y169.065 E.17536
G1 X174.346 Y169.065 E.0159
G1 X179.065 Y164.346 E.19785
G1 X179.065 Y163.809 E.0159
G1 X173.809 Y169.065 E.22034
G1 X173.273 Y169.065 E.0159
G1 X179.065 Y163.273 E.24283
G1 X179.065 Y162.737 E.0159
G1 X172.737 Y169.065 E.26532
G1 X172.2 Y169.065 E.0159
G1 X179.065 Y162.2 E.28781
G1 X179.065 Y161.664 E.0159
G1 X171.664 Y169.065 E.3103
G1 X171.127 Y169.065 E.0159
G1 X179.065 Y161.127 E.33279
G1 X179.065 Y160.591 E.0159
G1 X170.591 Y169.065 E.35528
G1 X170.054 Y169.065 E.0159
G1 X179.065 Y160.054 E.37777
G1 X179.065 Y159.518 E.0159
G1 X169.518 Y169.065 E.40026
G1 X168.982 Y169.065 E.0159
G1 X179.065 Y158.982 E.42275
G1 X179.065 Y158.445 E.0159
G1 X168.445 Y169.065 E.44524
G1 X167.909 Y169.065 E.0159
G1 X179.065 Y157.909 E.46773
G1 X179.065 Y157.372 E.0159
G1 X167.372 Y169.065 E.49022
G1 X166.836 Y169.065 E.0159
G1 X179.065 Y156.836 E.51271
G1 X179.065 Y156.3 E.0159
G1 X166.3 Y169.065 E.5352
G1 X165.763 Y169.065 E.0159
G1 X179.065 Y155.763 E.55769
G1 X179.065 Y155.227 E.0159
G1 X165.227 Y169.065 E.58018
G1 X164.69 Y169.065 E.0159
M73 P98 R0
G1 X179.065 Y154.69 E.60267
G1 X179.065 Y154.154 E.0159
G1 X164.154 Y169.065 E.62516
G1 X163.618 Y169.065 E.0159
G1 X179.065 Y153.618 E.64765
G1 X179.065 Y153.081 E.0159
G1 X163.081 Y169.065 E.67014
G1 X162.545 Y169.065 E.0159
G1 X179.065 Y152.545 E.69263
G1 X179.065 Y152.008 E.0159
G1 X162.008 Y169.065 E.71512
G1 X161.472 Y169.065 E.0159
G1 X179.065 Y151.472 E.73761
G1 X179.065 Y150.935 E.0159
G1 X160.935 Y169.065 E.7601
G1 X160.935 Y168.528 E.0159
G1 X178.528 Y150.935 E.73762
G1 X177.992 Y150.935 E.0159
G1 X160.935 Y167.992 E.71513
G1 X160.935 Y167.456 E.0159
G1 X177.456 Y150.935 E.69264
G1 X176.919 Y150.935 E.0159
G1 X160.935 Y166.919 E.67015
G1 X160.935 Y166.383 E.0159
G1 X176.383 Y150.935 E.64766
G1 X175.846 Y150.935 E.0159
G1 X160.935 Y165.846 E.62517
G1 X160.935 Y165.31 E.0159
G1 X175.31 Y150.935 E.60268
G1 X174.774 Y150.935 E.0159
G1 X160.935 Y164.774 E.58019
G1 X160.935 Y164.237 E.0159
G1 X174.237 Y150.935 E.5577
G1 X173.701 Y150.935 E.0159
G1 X160.935 Y163.701 E.53521
G1 X160.935 Y163.164 E.0159
G1 X173.164 Y150.935 E.51272
G1 X172.628 Y150.935 E.0159
G1 X160.935 Y162.628 E.49023
G1 X160.935 Y162.091 E.0159
G1 X172.092 Y150.935 E.46774
G1 X171.555 Y150.935 E.0159
G1 X160.935 Y161.555 E.44525
G1 X160.935 Y161.019 E.0159
G1 X171.019 Y150.935 E.42276
G1 X170.482 Y150.935 E.0159
G1 X160.935 Y160.482 E.40027
G1 X160.935 Y159.946 E.0159
G1 X169.946 Y150.935 E.37778
G1 X169.409 Y150.935 E.0159
G1 X160.935 Y159.409 E.35529
G1 X160.935 Y158.873 E.0159
G1 X168.873 Y150.935 E.3328
G1 X168.337 Y150.935 E.0159
G1 X160.935 Y158.337 E.31031
G1 X160.935 Y157.8 E.0159
G1 X167.8 Y150.935 E.28782
G1 X167.264 Y150.935 E.0159
G1 X160.935 Y157.264 E.26533
G1 X160.935 Y156.727 E.0159
G1 X166.727 Y150.935 E.24284
G1 X166.191 Y150.935 E.0159
G1 X160.935 Y156.191 E.22035
G1 X160.935 Y155.655 E.0159
G1 X165.655 Y150.935 E.19786
G1 X165.118 Y150.935 E.0159
G1 X160.935 Y155.118 E.17537
G1 X160.935 Y154.582 E.0159
G1 X164.582 Y150.935 E.15288
G1 X164.045 Y150.935 E.0159
G1 X160.935 Y154.045 E.13039
G1 X160.935 Y153.509 E.0159
G1 X163.509 Y150.935 E.1079
G1 X162.973 Y150.935 E.0159
G1 X160.935 Y152.973 E.08541
G1 X160.935 Y152.436 E.0159
G1 X162.436 Y150.935 E.06292
G1 X161.9 Y150.935 E.0159
G1 X160.935 Y151.9 E.04043
G1 X160.935 Y151.363 E.0159
G1 X161.533 Y150.766 E.02506
; CHANGE_LAYER
; Z_HEIGHT: 19.8
; LAYER_HEIGHT: 0.199999
; WIPE_START
G1 F15000
G1 X160.935 Y151.363 E-.32117
G1 X160.935 Y151.518 E-.05884
; WIPE_END
G1 E-.02 F1800
; layer num/total_layer_count: 99/100
; update layer progress
M73 L99
M991 S0 P98 ;notify layer change
G17
G3 Z20 I1.217 J0 P1  F60000
;========Date 20250611========
; SKIPPABLE_START
; SKIPTYPE: timelapse
M622.1 S1 ; for prev firware, default turned on

M1002 judge_flag timelapse_record_flag
M622 J1

M400

 ; timelapse without wipe tower
    M971 S11 C10 O0
    M1004 S5 P1  ; external shutter

M623

; SKIPPABLE_END

; OBJECT_ID: 15
G1 X179.398 Y169.398
G1 Z19.8
G1 E.4 F1800
; FEATURE: Inner wall
; LINE_WIDTH: 0.45
G1 F5326
G1 X160.602 Y169.398 E.59805
G1 X160.602 Y150.602 E.59805
G1 X179.398 Y150.602 E.59805
G1 X179.398 Y169.338 E.59614
G1 X179.79 Y169.79 F60000
; FEATURE: Outer wall
; LINE_WIDTH: 0.42
G1 F5326
M204 S5000
G1 X160.21 Y169.79 E.57708
G1 X160.21 Y150.21 E.57708
G1 X179.79 Y150.21 E.57708
G1 X179.79 Y169.73 E.57531
; WIPE_START
G1 F12000
M204 S10000
G1 X178.79 Y169.733 E-.38
; WIPE_END
G1 E-.02 F1800
G17
G3 Z20.2 I1.217 J.03 P1  F60000
G1 X179.234 Y151.533 Z20.2
G1 Z19.8
G1 E.4 F1800
; FEATURE: Internal solid infill
; LINE_WIDTH: 0.42222
G1 F5326
G1 X178.637 Y150.935 E.02504
G1 X178.101 Y150.935 E.0159
G1 X179.065 Y151.899 E.04042
G1 X179.065 Y152.436 E.0159
G1 X177.564 Y150.935 E.06291
G1 X177.028 Y150.935 E.0159
G1 X179.065 Y152.972 E.0854
G1 X179.065 Y153.509 E.0159
G1 X176.491 Y150.935 E.10789
G1 X175.955 Y150.935 E.0159
G1 X179.065 Y154.045 E.13038
G1 X179.065 Y154.581 E.0159
G1 X175.419 Y150.935 E.15287
G1 X174.882 Y150.935 E.0159
G1 X179.065 Y155.118 E.17536
G1 X179.065 Y155.654 E.0159
G1 X174.346 Y150.935 E.19785
G1 X173.809 Y150.935 E.0159
G1 X179.065 Y156.191 E.22034
G1 X179.065 Y156.727 E.0159
G1 X173.273 Y150.935 E.24283
G1 X172.737 Y150.935 E.0159
G1 X179.065 Y157.263 E.26532
G1 X179.065 Y157.8 E.0159
G1 X172.2 Y150.935 E.28781
G1 X171.664 Y150.935 E.0159
G1 X179.065 Y158.336 E.3103
G1 X179.065 Y158.873 E.0159
G1 X171.127 Y150.935 E.33279
G1 X170.591 Y150.935 E.0159
G1 X179.065 Y159.409 E.35528
G1 X179.065 Y159.946 E.0159
G1 X170.054 Y150.935 E.37777
G1 X169.518 Y150.935 E.0159
G1 X179.065 Y160.482 E.40026
G1 X179.065 Y161.018 E.0159
G1 X168.982 Y150.935 E.42275
G1 X168.445 Y150.935 E.0159
G1 X179.065 Y161.555 E.44524
G1 X179.065 Y162.091 E.0159
G1 X167.909 Y150.935 E.46773
G1 X167.372 Y150.935 E.0159
G1 X179.065 Y162.628 E.49022
G1 X179.065 Y163.164 E.0159
G1 X166.836 Y150.935 E.51271
G1 X166.3 Y150.935 E.0159
G1 X179.065 Y163.7 E.5352
G1 X179.065 Y164.237 E.0159
G1 X165.763 Y150.935 E.55769
G1 X165.227 Y150.935 E.0159
G1 X179.065 Y164.773 E.58018
G1 X179.065 Y165.31 E.0159
G1 X164.69 Y150.935 E.60267
G1 X164.154 Y150.935 E.0159
G1 X179.065 Y165.846 E.62516
G1 X179.065 Y166.382 E.0159
G1 X163.618 Y150.935 E.64765
G1 X163.081 Y150.935 E.0159
G1 X179.065 Y166.919 E.67014
G1 X179.065 Y167.455 E.0159
G1 X162.545 Y150.935 E.69263
G1 X162.008 Y150.935 E.0159
G1 X179.065 Y167.992 E.71512
G1 X179.065 Y168.528 E.0159
G1 X161.472 Y150.935 E.73761
G1 X160.936 Y150.935 E.0159
G1 X179.065 Y169.065 E.7601
G1 X178.528 Y169.065 E.0159
G1 X160.935 Y151.472 E.73762
G1 X160.935 Y152.008 E.0159
G1 X177.992 Y169.065 E.71513
G1 X177.456 Y169.065 E.0159
G1 X160.935 Y152.544 E.69264
G1 X160.935 Y153.081 E.0159
G1 X176.919 Y169.065 E.67015
G1 X176.383 Y169.065 E.0159
G1 X160.935 Y153.617 E.64766
G1 X160.935 Y154.154 E.0159
G1 X175.846 Y169.065 E.62517
G1 X175.31 Y169.065 E.0159
G1 X160.935 Y154.69 E.60268
G1 X160.935 Y155.226 E.0159
G1 X174.774 Y169.065 E.58019
G1 X174.237 Y169.065 E.0159
G1 X160.935 Y155.763 E.5577
G1 X160.935 Y156.299 E.0159
G1 X173.701 Y169.065 E.53521
G1 X173.164 Y169.065 E.0159
G1 X160.935 Y156.836 E.51272
G1 X160.935 Y157.372 E.0159
G1 X172.628 Y169.065 E.49023
G1 X172.092 Y169.065 E.0159
G1 X160.935 Y157.908 E.46774
G1 X160.935 Y158.445 E.0159
G1 X171.555 Y169.065 E.44525
G1 X171.019 Y169.065 E.0159
G1 X160.935 Y158.981 E.42276
G1 X160.935 Y159.518 E.0159
G1 X170.482 Y169.065 E.40027
G1 X169.946 Y169.065 E.0159
G1 X160.935 Y160.054 E.37778
G1 X160.935 Y160.591 E.0159
G1 X169.409 Y169.065 E.35529
G1 X168.873 Y169.065 E.0159
G1 X160.935 Y161.127 E.3328
G1 X160.935 Y161.663 E.0159
G1 X168.337 Y169.065 E.31031
G1 X167.8 Y169.065 E.0159
G1 X160.935 Y162.2 E.28782
G1 X160.935 Y162.736 E.0159
G1 X167.264 Y169.065 E.26533
G1 X166.727 Y169.065 E.0159
G1 X160.935 Y163.273 E.24284
G1 X160.935 Y163.809 E.0159
G1 X166.191 Y169.065 E.22035
G1 X165.655 Y169.065 E.0159
G1 X160.935 Y164.345 E.19786
G1 X160.935 Y164.882 E.0159
G1 X165.118 Y169.065 E.17537
G1 X164.582 Y169.065 E.0159
G1 X160.935 Y165.418 E.15288
G1 X160.935 Y165.955 E.0159
G1 X164.045 Y169.065 E.13039
G1 X163.509 Y169.065 E.0159
G1 X160.935 Y166.491 E.1079
G1 X160.935 Y167.027 E.0159
G1 X162.973 Y169.065 E.08541
G1 X162.436 Y169.065 E.0159
G1 X160.935 Y167.564 E.06292
G1 X160.935 Y168.1 E.0159
G1 X161.9 Y169.065 E.04043
G1 X161.363 Y169.065 E.0159
G1 X160.766 Y168.467 E.02506
; CHANGE_LAYER
; Z_HEIGHT: 20
; LAYER_HEIGHT: 0.200001
; WIPE_START
G1 F15000
G1 X161.363 Y169.065 E-.32117
G1 X161.518 Y169.065 E-.05883
; WIPE_END
G1 E-.02 F1800
; layer num/total_layer_count: 100/100
; update layer progress
M73 L100
M991 S0 P99 ;notify layer change
G17
G3 Z20.2 I1.217 J0 P1  F60000
;========Date 20250611========
; SKIPPABLE_START
; SKIPTYPE: timelapse
M622.1 S1 ; for prev firware, default turned on

M1002 judge_flag timelapse_record_flag
M622 J1

M400

 ; timelapse without wipe tower
    M971 S11 C10 O0
    M1004 S5 P1  ; external shutter

M623

; SKIPPABLE_END

; OBJECT_ID: 15
G1 X179.79 Y169.79
G1 Z20
G1 E.4 F1800
; FEATURE: Outer wall
; LINE_WIDTH: 0.42
G1 F5749
M204 S5000
G1 X160.21 Y169.79 E.57708
G1 X160.21 Y150.21 E.57708
G1 X179.79 Y150.21 E.57708
G1 X179.79 Y169.73 E.57531
M204 S10000
G1 X179.583 Y168.815 F60000
; FEATURE: Top surface
G1 F5749
M204 S2000
G1 X178.815 Y169.583 E.03201
G1 X178.281 Y169.583
G1 X179.583 Y168.281 E.05424
G1 X179.583 Y167.748
G1 X177.748 Y169.583 E.07646
G1 X177.215 Y169.583
G1 X179.583 Y167.215 E.09869
G1 X179.583 Y166.682
G1 X176.682 Y169.583 E.12092
G1 X176.148 Y169.583
G1 X179.583 Y166.148 E.14314
G1 X179.583 Y165.615
G1 X175.615 Y169.583 E.16537
G1 X175.082 Y169.583
G1 X179.583 Y165.082 E.1876
G1 X179.583 Y164.549
G1 X174.549 Y169.583 E.20982
G1 X174.015 Y169.583
G1 X179.583 Y164.015 E.23205
G1 X179.583 Y163.482
G1 X173.482 Y169.583 E.25428
G1 X172.949 Y169.583
G1 X179.583 Y162.949 E.2765
G1 X179.583 Y162.416
M73 P99 R0
G1 X172.416 Y169.583 E.29873
G1 X171.882 Y169.583
G1 X179.583 Y161.882 E.32096
G1 X179.583 Y161.349
G1 X171.349 Y169.583 E.34318
G1 X170.816 Y169.583
G1 X179.583 Y160.816 E.36541
G1 X179.583 Y160.283
G1 X170.283 Y169.583 E.38764
G1 X169.749 Y169.583
G1 X179.583 Y159.749 E.40986
G1 X179.583 Y159.216
G1 X169.216 Y169.583 E.43209
G1 X168.683 Y169.583
G1 X179.583 Y158.683 E.45432
G1 X179.583 Y158.15
G1 X168.15 Y169.583 E.47655
G1 X167.616 Y169.583
G1 X179.583 Y157.616 E.49877
G1 X179.583 Y157.083
G1 X167.083 Y169.583 E.521
G1 X166.55 Y169.583
G1 X179.583 Y156.55 E.54323
G1 X179.583 Y156.016
G1 X166.017 Y169.583 E.56545
G1 X165.483 Y169.583
G1 X179.583 Y155.483 E.58768
G1 X179.583 Y154.95
G1 X164.95 Y169.583 E.60991
G1 X164.417 Y169.583
G1 X179.583 Y154.417 E.63213
G1 X179.583 Y153.883
G1 X163.883 Y169.583 E.65436
G1 X163.35 Y169.583
G1 X179.583 Y153.35 E.67659
G1 X179.583 Y152.817
G1 X162.817 Y169.583 E.69881
G1 X162.284 Y169.583
G1 X179.583 Y152.284 E.72104
G1 X179.583 Y151.75
G1 X161.75 Y169.583 E.74327
G1 X161.217 Y169.583
G1 X179.583 Y151.217 E.76549
G1 X179.583 Y150.684
G1 X160.684 Y169.583 E.78772
G1 X160.417 Y169.316
G1 X179.316 Y150.417 E.78771
G1 X178.783 Y150.417
G1 X160.417 Y168.783 E.76549
G1 X160.417 Y168.249
G1 X178.249 Y150.417 E.74326
G1 X177.716 Y150.417
G1 X160.417 Y167.716 E.72103
G1 X160.417 Y167.183
G1 X177.183 Y150.417 E.69881
G1 X176.65 Y150.417
G1 X160.417 Y166.65 E.67658
G1 X160.417 Y166.116
G1 X176.116 Y150.417 E.65435
G1 X175.583 Y150.417
G1 X160.417 Y165.583 E.63213
G1 X160.417 Y165.05
G1 X175.05 Y150.417 E.6099
G1 X174.517 Y150.417
G1 X160.417 Y164.517 E.58767
G1 X160.417 Y163.983
G1 X173.983 Y150.417 E.56545
G1 X173.45 Y150.417
G1 X160.417 Y163.45 E.54322
G1 X160.417 Y162.917
G1 X172.917 Y150.417 E.52099
G1 X172.384 Y150.417
G1 X160.417 Y162.384 E.49876
G1 X160.417 Y161.85
G1 X171.85 Y150.417 E.47654
G1 X171.317 Y150.417
G1 X160.417 Y161.317 E.45431
G1 X160.417 Y160.784
G1 X170.784 Y150.417 E.43208
G1 X170.251 Y150.417
G1 X160.417 Y160.251 E.40986
G1 X160.417 Y159.717
G1 X169.717 Y150.417 E.38763
G1 X169.184 Y150.417
G1 X160.417 Y159.184 E.3654
G1 X160.417 Y158.651
G1 X168.651 Y150.417 E.34318
G1 X168.118 Y150.417
G1 X160.417 Y158.118 E.32095
G1 X160.417 Y157.584
G1 X167.584 Y150.417 E.29872
G1 X167.051 Y150.417
G1 X160.417 Y157.051 E.2765
G1 X160.417 Y156.518
G1 X166.518 Y150.417 E.25427
G1 X165.985 Y150.417
G1 X160.417 Y155.984 E.23204
G1 X160.417 Y155.451
G1 X165.451 Y150.417 E.20982
G1 X164.918 Y150.417
G1 X160.417 Y154.918 E.18759
G1 X160.417 Y154.385
G1 X164.385 Y150.417 E.16536
G1 X163.851 Y150.417
G1 X160.417 Y153.851 E.14314
G1 X160.417 Y153.318
G1 X163.318 Y150.417 E.12091
G1 X162.785 Y150.417
G1 X160.417 Y152.785 E.09868
G1 X160.417 Y152.252
G1 X162.252 Y150.417 E.07646
G1 X161.718 Y150.417
G1 X160.417 Y151.718 E.05423
G1 X160.417 Y151.185
G1 X161.185 Y150.417 E.032
; close powerlost recovery
M1003 S0
; WIPE_START
G1 F12000
M204 S10000
G1 X160.478 Y151.124 E-.38
; WIPE_END
G1 E-.02 F1800
M106 S0
M106 P2 S0
M981 S0 P20000 ; close spaghetti detector
; FEATURE: Custom
; MACHINE_END_GCODE_START
; filament end gcode 
;===== date: 2025/02/05 =====================
;===== H2S =====================
G392 S0 ;turn off nozzle clog detect
M993 A0 B0 C0 ; nozzle cam detection not allowed.


M400 ; wait for buffer to clear
G92 E0 ; zero the extruder
G1 E-0.8 F1800 ; retract
G1 Z20.5 F900 ; lower z a little

G90
G150.3



M141 S0 ; turn off chamber heating
M140 S0 ; turn off bed
M106 S0 ; turn off fan
M106 P2 S0 ; turn off remote part cooling fan
M106 P3 S0 ; turn off chamber cooling fan

; pull back filament to AMS
M620 S65535
T65535
G150.2
M621 S65535

G150.3

M104 S0; turn off hotend

M400 ; wait all motion done
M17 S
M17 Z0.4 ; lower z motor current to reduce impact if there is something in the bottom

    G1 Z120 F600
    G1 Z118

M400 P100
M17 R ; restore z current

M220 S100  ; Reset feedrate magnitude
M201.2 K1.0 ; Reset acc magnitude
M73.2   R1.0 ;Reset left time magnitude
M1002 set_gcode_claim_speed_level : 0

M1015.4 S0 K0 ;disable air printing detect
;=====printer finish  sound=========
M17
M400 S1
M1006 S1
M1006 A53 B10 L99 C53 D10 M99 E53 F10 N99 
M1006 A57 B10 L99 C57 D10 M99 E57 F10 N99 
M1006 A0 B15 L0 C0 D15 M0 E0 F15 N0 
M1006 A53 B10 L99 C53 D10 M99 E53 F10 N99 
M1006 A57 B10 L99 C57 D10 M99 E57 F10 N99 
M1006 A0 B15 L0 C0 D15 M0 E0 F15 N0 
M1006 A48 B10 L99 C48 D10 M99 E48 F10 N99 
M1006 A0 B15 L0 C0 D15 M0 E0 F15 N0 
M1006 A60 B10 L99 C60 D10 M99 E60 F10 N99 
M1006 W
;=====printer finish  sound=========
M400
M18

M141 S0;set chamber_temperature
M73 P100 R0
; EXECUTABLE_BLOCK_END

