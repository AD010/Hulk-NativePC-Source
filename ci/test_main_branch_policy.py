#!/usr/bin/env python3
import unittest

from require_main_branch import policy_error


class MainBranchPolicyTests(unittest.TestCase):
    def test_local_main_is_allowed(self):
        self.assertIsNone(policy_error({}, "main"))

    def test_local_feature_branch_is_rejected(self):
        self.assertIn("prohibited", policy_error({}, "work/fix-gamma"))

    def test_detached_checkout_is_rejected(self):
        self.assertIn("detached HEAD", policy_error({}, ""))

    def test_actions_push_main_is_allowed(self):
        env = {
            "GITHUB_ACTIONS": "true",
            "GITHUB_REPOSITORY": "AD010/Hulk-NativePC-Source",
            "GITHUB_REF": "refs/heads/main",
            "GITHUB_EVENT_NAME": "push",
        }
        self.assertIsNone(policy_error(env, ""))

    def test_actions_manual_dispatch_main_is_allowed(self):
        env = {
            "GITHUB_ACTIONS": "true",
            "GITHUB_REPOSITORY": "AD010/Hulk-NativePC-Source",
            "GITHUB_REF": "refs/heads/main",
            "GITHUB_EVENT_NAME": "workflow_dispatch",
        }
        self.assertIsNone(policy_error(env, ""))

    def test_actions_feature_branch_is_rejected(self):
        env = {
            "GITHUB_ACTIONS": "true",
            "GITHUB_REPOSITORY": "AD010/Hulk-NativePC-Source",
            "GITHUB_REF": "refs/heads/work/agent-branch",
            "GITHUB_EVENT_NAME": "push",
        }
        self.assertIn("refs/heads/main", policy_error(env, ""))

    def test_pull_request_ref_is_rejected(self):
        env = {
            "GITHUB_ACTIONS": "true",
            "GITHUB_REPOSITORY": "AD010/Hulk-NativePC-Source",
            "GITHUB_REF": "refs/pull/42/merge",
            "GITHUB_EVENT_NAME": "pull_request",
        }
        self.assertIsNotNone(policy_error(env, ""))

    def test_wrong_repository_is_rejected(self):
        env = {
            "GITHUB_ACTIONS": "true",
            "GITHUB_REPOSITORY": "someone/fork",
            "GITHUB_REF": "refs/heads/main",
            "GITHUB_EVENT_NAME": "push",
        }
        self.assertIn("unexpected repository", policy_error(env, ""))


if __name__ == "__main__":
    unittest.main()
