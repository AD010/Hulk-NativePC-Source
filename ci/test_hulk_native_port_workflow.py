#!/usr/bin/env python3
"""Guard the manually selectable native_port Actions build."""
from pathlib import Path
import unittest

ROOT = Path(__file__).resolve().parents[1]
WORKFLOW = ROOT / ".github" / "workflows" / "hulk-free-windows.yml"


class NativePortWorkflowTests(unittest.TestCase):
    def test_native_port_is_the_manual_default_target(self):
        text = WORKFLOW.read_text(encoding="utf-8")
        self.assertIn("workflow_dispatch:", text)
        self.assertIn("default: native_port", text)
        self.assertIn("- native_port", text)
        self.assertIn("inputs.target == 'native_port'", text)

    def test_native_port_actions_expressions_are_not_escaped(self):
        text = WORKFLOW.read_text(encoding="utf-8")
        job = text.split("  native_port:", 1)[1].split("\n  build:", 1)[0]
        self.assertNotIn("\\\\${{", job)
        self.assertIn("ref: ${{ github.sha }}", job)
        self.assertIn("GH_TOKEN: ${{ secrets.HULK_PRIVATE_REPO_TOKEN }}", job)

    def test_existing_application_builder_is_invoked(self):
        text = WORKFLOW.read_text(encoding="utf-8")
        self.assertIn("native_port/BUILD_WINDOWS.ps1 -GameRoot $gameRoot -EorNative", text)
        self.assertIn("native_port/out/HULK_NATIVE_PC_TEST", text)
        self.assertIn("incredible_hulk.exe", text)
        job = text.split("  native_port:", 1)[1].split("\n  build:", 1)[0]
        self.assertNotIn("HulkXexNative.exe", job)

    def test_native_port_binary_delivery_is_private_only(self):
        text = WORKFLOW.read_text(encoding="utf-8")
        job = text.split("  native_port:", 1)[1].split("\n  build:", 1)[0]
        self.assertIn("repos/AD010/hulk-cloud", job)
        self.assertIn("gh release upload hulk-ci-input-on-publish", job)
        self.assertNotIn("actions/upload-artifact@", job)
        self.assertIn("HULK_PINNED_XEX_SHA256", job)

    def test_manual_workflow_remains_the_only_trigger(self):
        text = WORKFLOW.read_text(encoding="utf-8")
        self.assertIn("workflow_dispatch:", text)
        self.assertNotIn("\n  push:", text)
        self.assertNotIn("\n  pull_request:", text)


if __name__ == "__main__":
    unittest.main()
