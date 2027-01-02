import copy
import json
import unittest

import profile_catalog as catalog


class ProfileContractTest(unittest.TestCase):
    def setUp(self):
        self.data = json.loads((catalog.ROOT / "profiles/game-profiles.json").read_bytes())

    def test_current_contract(self):
        entries = catalog.validate(self.data)
        self.assertEqual(18, sum(p["remote_play_policy"] == "allow" for p in entries))
        for key in ("dconsen", "dc2fy", "cdcd", "cdcd2", "tpsakura"):
            entry = next(p for p in entries if p["id"] == key)
            self.assertEqual("deny", entry["remote_play_policy"])
            self.assertEqual("unverified", entry["save_format"]["kind"])

    def test_duplicate_ids_are_rejected(self):
        self.data["profiles"].append(copy.deepcopy(self.data["profiles"][0]))
        with self.assertRaises(ValueError):
            catalog.validate(self.data)

    def test_invalid_root_is_rejected(self):
        for value in (None, [], 1, "adv32"):
            with self.subTest(value=value), self.assertRaises(ValueError):
                catalog.validate(value)

    def test_strings_are_escaped_for_each_language(self):
        self.assertEqual('"日本語\\n\\t\\u{8}\\u{c}\\\"\\\\"', catalog.rust_quoted('日本語\n\t\b\f"\\'))
        self.assertEqual('"\\u65e5\\u672c\\u8a9e"', catalog.quoted('日本語'))

    def test_unknown_engine_version_fields_and_enums_are_rejected(self):
        for field, value in (("engine", "kirikiri"), ("schema_version", 2), ("schema_version", True), ("extra", 1)):
            with self.subTest(field=field, value=value):
                data = copy.deepcopy(self.data)
                data[field] = value
                with self.assertRaises(ValueError):
                    catalog.validate(data)
        for field, value in (("tier", "other"), ("remote_play_policy", "maybe"), ("mes_dialects", ["NeXAS"]),
                             ("mes_dialects", ["Modern", "Modern"]), ("display_name", " "), ("extra", 1)):
            with self.subTest(field=field, value=value):
                data = copy.deepcopy(self.data)
                data["profiles"][0][field] = value
                with self.assertRaises(ValueError):
                    catalog.validate(data)

    def test_missing_native_prefix_is_rejected(self):
        self.data["profiles"][0]["save_format"]["native_prefix"] = ""
        with self.assertRaises(ValueError):
            catalog.validate(self.data)

    def test_generic_permission_requires_a_contract_change(self):
        entry = next(p for p in self.data["profiles"] if p["tier"] == "generic")
        entry["remote_play_policy"] = "allow"
        with self.assertRaises(ValueError):
            catalog.validate(self.data)

    def test_generators_are_deterministic(self):
        entries = catalog.validate(self.data)
        for generate in (catalog.java_source, catalog.rust_source):
            self.assertEqual(generate(entries, "digest"), generate(copy.deepcopy(entries), "digest"))


if __name__ == "__main__":
    unittest.main()
