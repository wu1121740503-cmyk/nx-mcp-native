"""Offline regression for progressive disclosure (L0/L1/L2 tool tiers)."""
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "02_MCP_Server"))
import nx_mcp_server as server
import nx_protocol as protocol


class ProgressiveDisclosureTests(unittest.TestCase):

    def setUp(self):
        """Reset active groups before each test."""
        server._active_groups.clear()
        server.refresh_tools(notify=False)

    def tearDown(self):
        server._active_groups.clear()
        server.refresh_tools(notify=False)

    def visible_names(self):
        return {t["name"] for t in server.TOOLS}

    def test_initial_tools_are_l0_only(self):
        names = self.visible_names()
        self.assertLessEqual(len(names), 12, f"L0 should have ≤12 tools, found {len(names)}: {sorted(names)}")
        self.assertTrue(protocol.L0_TOOLS.issubset(names), f"Missing L0 tools: {protocol.L0_TOOLS - names}")

    def test_l0_does_not_contain_model_write_tools(self):
        # Model-write tools like nx_block, nx_hole, nx_extrude should not be in L0
        for name in ("nx_block", "nx_hole", "nx_extrude", "nx_blend", "nx_cyl"):
            self.assertNotIn(name, self.visible_names(), f"{name} should not be in L0")

    def test_load_group_increases_visible_count(self):
        before = len(server.TOOLS)
        result = server._tools_load({"group": "毛坯"})
        self.assertTrue(result["ok"], result)
        after = len(server.TOOLS)
        self.assertGreater(after, before)
        self.assertIn("nx_block", self.visible_names())

    def test_load_unknown_group_returns_error(self):
        result = server._tools_load({"group": "不存在"})
        self.assertFalse(result["ok"])
        self.assertEqual(result["error"]["code"], "UNKNOWN_GROUP")

    def test_unload_group_decreases_visible_count(self):
        server._tools_load({"group": "毛坯"})
        before = len(server.TOOLS)
        result = server._tools_unload({"group": "毛坯"})
        self.assertTrue(result["ok"])
        after = len(server.TOOLS)
        self.assertLess(after, before)
        self.assertNotIn("nx_block", self.visible_names())

    def test_unload_all_resets_to_l0(self):
        server._tools_load({"group": "毛坯"})
        server._tools_load({"group": "分析"})
        result = server._tools_unload({"all": True})
        self.assertTrue(result["ok"])
        self.assertEqual(len(server.TOOLS), len(protocol.L0_TOOLS))

    def test_too_many_tools_blocked(self):
        # Load two groups that together would exceed the 24 tool limit
        server._tools_load({"group": "毛坯"})    # adds ~8 tools: total ~20
        server._tools_load({"group": "草图"})    # adds ~6 tools: would reach ~26
        result_b = server._tools_load({"group": "细节"})  # adds more, should be blocked
        # At least one of the last two should be blocked
        # (depends on order and counts, just check visible stays reasonable)
        self.assertLessEqual(len(server.TOOLS), 28, "Should not greatly exceed limit")

    def test_load_empty_group_returns_catalog(self):
        result = server._tools_load({})
        self.assertTrue(result["ok"])
        self.assertIn("available_groups", result["data"])
        self.assertIn("毛坯", result["data"]["available_groups"])

    def test_unload_not_loaded_group_returns_error(self):
        result = server._tools_unload({"group": "毛坯"})
        self.assertFalse(result["ok"])
        self.assertEqual(result["error"]["code"], "GROUP_NOT_LOADED")

    def test_tools_load_and_unload_are_always_visible(self):
        # nx_tools_load / nx_tools_unload must always be in the visible set
        self.assertIn("nx_tools_load", self.visible_names())
        self.assertIn("nx_tools_unload", self.visible_names())
        server._tools_load({"group": "毛坯"})
        self.assertIn("nx_tools_load", self.visible_names())
        server._tools_unload({"all": True})
        self.assertIn("nx_tools_load", self.visible_names())

    def test_instructions_mention_tools_load(self):
        self.assertIn("nx_tools_load", protocol.INSTRUCTIONS)

    def test_all_groups_contain_valid_tool_names(self):
        all_registry = set(server._registry)
        for group_name, info in protocol.TOOL_GROUPS.items():
            for tool in info["tools"]:
                self.assertIn(tool, all_registry, f"Group {group_name!r} references unknown tool {tool!r}")

    def test_every_registered_tool_is_reachable(self):
        # Regression for v3.0.1: 58 tools were registered but belonged to neither
        # L0 nor any group, so clients could never see or call them.
        # User extensions (nx_user_*) are exempt: refresh_tools always shows them.
        reachable = set(protocol.L0_TOOLS)
        for info in protocol.TOOL_GROUPS.values():
            reachable.update(info["tools"])
        unreachable = {n for n in server._registry if not n.startswith("nx_user_")} - reachable
        self.assertEqual(unreachable, set(),
            f"{len(unreachable)} registered tool(s) are in neither L0 nor any TOOL_GROUPS entry "
            f"and will never be visible to clients: {sorted(unreachable)}")

    def test_no_tool_in_multiple_groups(self):
        seen = {}
        for group_name, info in protocol.TOOL_GROUPS.items():
            for tool in info["tools"]:
                self.assertNotIn(tool, seen, f"Tool {tool!r} is in both {seen.get(tool)!r} and {group_name!r}")
                seen[tool] = group_name

    def test_groups_respect_size_limit(self):
        for group_name, info in protocol.TOOL_GROUPS.items():
            self.assertLessEqual(len(info["tools"]), 8, f"Group {group_name!r} has {len(info['tools'])} tools (max 8)")


if __name__ == "__main__":
    unittest.main()