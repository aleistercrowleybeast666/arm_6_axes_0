# SRA 1.4 机械模型

`arm_r9f/link_0.stl` 至 `link_6.stl` 是本项目已用于 SRA 1.4 仿真的二进制网格，顶点单位 mm，各自在 [ArmV14Model.fk_all](../tools/arm_sim/arm_v14.py) 对应的局部坐标系。0 为固定底座，1 至 6 分别跟随 J1 至 J6。仿真和控制台共用这组几何。网格不包含完整线缆和工作台环境。

本机原始工程包 `3D_model/SRA_ver1.4.zip` 包含额外参考工程及二进制依赖，未纳入 Git。其 SHA-256 为 `4c246eeaa3d75206d65d78b05ab7839c021e1ce51e7e5590522c157a1c7e41d7`。历史 `SRA_ver1.rar` 仅用于存档。
