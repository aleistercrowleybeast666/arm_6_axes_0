"""Safety-gated LLM / VLM tool-calling router for Arm-R9F (SRA_ver1.4).

Validates every LLM-generated tool call against joint limits, coupled table clearance,
3D FCL collision, and continuous motor torque limits before dispatching to ArmClient.
Returns structured JSON diagnostics so an LLM can self-correct rejected plans.
"""
from __future__ import annotations

import json
from pathlib import Path
from typing import Any, Callable, Dict, Optional

from .arm_client import ArmClient, ArmSafetyError

SCHEMA_PATH = Path(__file__).resolve().parent / "llm_tools_schema.json"


class ArmLlmToolRouter:
    """Executes structured LLM tool calls with deterministic safety guardrails."""

    def __init__(
        self,
        client: ArmClient,
        *,
        max_llm_speed_pct: int = 60,
        camera_provider: Optional[Callable[[str, str], dict]] = None,
    ):
        self.client = client
        self.max_llm_speed_pct = int(max_llm_speed_pct)
        self.camera_provider = camera_provider

    @staticmethod
    def get_tool_schemas() -> dict:
        return json.loads(SCHEMA_PATH.read_text(encoding="utf-8"))

    def dispatch(self, tool_name: str, arguments: Optional[Dict[str, Any]] = None) -> Dict[str, Any]:
        args = dict(arguments or {})
        try:
            if tool_name == "get_robot_state":
                return {"ok": True, "state": self.client.get_state()}

            if tool_name == "return_to_initial_pose":
                wait = bool(args.get("wait", True))
                return {"ok": True, "result": self.client.return_to_init(wait=wait)}

            if tool_name == "move_to_named_pose":
                pose_name = str(args["pose_name"])
                speed = min(self.max_llm_speed_pct, int(args.get("speed_pct", 40)))
                return {"ok": True, "result": self.client.move_named(pose_name, speed_pct=speed)}

            if tool_name == "move_joints":
                joints_deg = args["joints_deg"]
                speed = min(self.max_llm_speed_pct, int(args.get("speed_pct", 40)))
                if args.get("dry_run", False):
                    check = self.client.validate_pose_deg(joints_deg, check_collision=True)
                    return {"ok": True, "dryRun": True, "plan": check}
                return {"ok": True, "result": self.client.move_joints(joints_deg, speed_pct=speed)}

            if tool_name == "plan_and_move_cartesian":
                pos_mm = [float(args["x_mm"]), float(args["y_mm"]), float(args["z_mm"])]
                euler = args.get("euler_xyz_deg")
                speed = min(self.max_llm_speed_pct, int(args.get("speed_pct", 35)))
                plan = self.client.plan_cartesian(pos_mm, euler_xyz_deg=euler, check_collision=True)
                if not args.get("execute", False):
                    return {"ok": True, "executed": False, "plan": plan}
                res = self.client.move_joints(plan["jointsDeg"], speed_pct=speed)
                return {"ok": True, "executed": True, "plan": plan, "result": res}

            if tool_name == "emergency_stop":
                return {"ok": True, "result": self.client.stop()}

            if tool_name == "observe_scene_camera":
                if self.camera_provider is None:
                    return {
                        "ok": False,
                        "error_code": "camera_not_connected",
                        "message": "Camera hardware is not mounted yet; register camera_provider once calibrated.",
                    }
                return {
                    "ok": True,
                    "scene": self.camera_provider(str(args.get("camera_id", "wrist_rgbd")), str(args.get("query", ""))),
                }

            return {"ok": False, "error_code": "unknown_tool", "message": f"Unsupported tool '{tool_name}'"}

        except ArmSafetyError as exc:
            return {
                "ok": False,
                "error_code": "safety_rejected",
                "message": str(exc),
                "hint": "Adjust target pose inside soft limits / table clearance (q2+q3<=115 deg, Z>=35 mm) and retry.",
            }
        except Exception as exc:
            return {"ok": False, "error_code": "execution_error", "message": str(exc)}
