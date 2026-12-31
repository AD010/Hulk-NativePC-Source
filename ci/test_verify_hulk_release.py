#!/usr/bin/env python3
"""Synthetic Windows ZIP regression; no game code or copyrighted assets."""
import tempfile
import unittest
import zipfile
from pathlib import Path
from verify_hulk_release import CORE, verify, report_runtime_imports_in_zip
from unittest.mock import patch
import hashlib
import json
import stage_hulk_private_eor_pack as private_pack

CONFIG = """hulk_eor_exclusive_vulkan = true
hulk_eor_vulkan_replay = true
hulk_eor_xdk_capture = true
window_width = 0
window_height = 0
hulk_world_anisotropy = 16
hulk_native_mnk = true
hulk_native_mnk_force = true
hulk_original_havok_catchup = false
hulk_original_fog_distance_multiplier = 1
hulk_native_pc_saves = true
hulk_xaudio2_output = true
fullscreen = true
mnk_mode = false
audio_mute = false
vsync = false
fullscreen_exclusive = false
hulk_guest_swap_fps_cap = 0
hulk_bind_forward = "W"
hulk_bind_backward = "S"
hulk_bind_left = "A"
hulk_bind_right = "D"
hulk_bind_confirm = "Space"
hulk_bind_primary = "MouseLeft"
hulk_bind_lb = "Q"
hulk_bind_rb = "R"
hulk_bind_lt = "Shift"
hulk_bind_rt = "Ctrl"
hulk_bind_start = "Enter"
hulk_bind_select = "Tab"
hulk_bind_rstick_click = "MouseMiddle"
hulk_bind_walk = "C"
hulk_bind_menu_up = "Up"
hulk_bind_menu_down = "Down"
hulk_bind_menu_left = "Left"
hulk_bind_menu_right = "Right"
hulk_bind_back = "F"
hulk_bind_secondary = "MouseRight"
hulk_bind_alt_back = "E"
"""

class NativeReleaseTests(unittest.TestCase):
    def check(self, config=CONFIG, extra=None, valid=True):
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "release.zip"
            with zipfile.ZipFile(path, "w") as archive:
                for name in sorted(CORE):
                    archive.writestr(name, config if name.endswith(".toml") else b"test")
                if extra:
                    archive.writestr(extra, b"test")
            if valid:
                self.assertEqual(set(verify(path)), CORE)
            else:
                with self.assertRaises(ValueError):
                    verify(path)

    def test_native_only(self):
        self.check()
        for key in ("video_mode_height", "resolution_scale", "native_x_renderer",
                    "native_x_renderer_resolution_scale", "anisotropic_override"):
            self.check(CONFIG + key + " = 1\n", valid=False)
        for dll in ("amd_fidelityfx_vk.dll", "nvngx_dlss.dll", "native_x_renderer.dll", "rexgpu-xenos.dll"):
            self.check(extra=dll, valid=False)
        self.check(CONFIG.replace("window_height = 0", "window_height = 720"), valid=False)
        self.check(CONFIG.replace("hulk_eor_vulkan_replay = true",
                                  "hulk_eor_vulkan_replay = false"), valid=False)

    def test_independent_vulkan_release_rejects_xenos_gpu_import(self):
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "release.zip"
            with zipfile.ZipFile(path, "w") as archive:
                for name in sorted(CORE):
                    archive.writestr(name, CONFIG if name.endswith(".toml") else b"test")
            report = {
                "binaries": {"incredible_hulk.exe": {"rexruntime.dll": "app_local"},
                             "rexruntime.dll": {"rexgpu-xenos.dll": "app_local"}},
                "unresolved_external": [], "requires_system_vc_redist": [],
            }
            with patch("verify_hulk_release.shutil.which", return_value="dumpbin"):
                with patch("verify_hulk_release.audit_directory", return_value=report):
                    with self.assertRaisesRegex(ValueError, "SDK GPU plugin"):
                        report_runtime_imports_in_zip(path)

    def test_developer_only_settings_rejected(self):
        for key in ("hulk_mouse_diagnostics", "hulk_guest_thread_probe", "hulk_world_stream_trace", "hulk_frame_probe"):
            for value in ("true", "false"):
                self.check(CONFIG + key + " = " + value + "\n", valid=False)

    def test_retired_implementation_not_in_binary(self):
        from verify_hulk_release import RETAIL_FORBIDDEN_MARKERS
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "release.zip"
            for binary, labels in RETAIL_FORBIDDEN_MARKERS.items():
                for label in labels:
                    for encoding in ("ascii", "utf-16-le"):
                        with zipfile.ZipFile(path, "w") as archive:
                            for name in sorted(CORE):
                                data = CONFIG.encode() if name.endswith(".toml") else b"test"
                                if name == binary:
                                    # Exercise a marker crossing the read-chunk boundary.
                                    data = b"x" * (1024 * 1024 - 3) + label.encode(encoding)
                                archive.writestr(name, data)
                        with self.assertRaisesRegex(ValueError, "Retired developer implementation"):
                            verify(path)

    def test_required_native_defaults(self):
        for key in ("hulk_eor_exclusive_vulkan", "hulk_eor_vulkan_replay", "hulk_eor_xdk_capture", "hulk_native_mnk", "hulk_native_mnk_force", "hulk_native_pc_saves", "hulk_xaudio2_output", "fullscreen"):
            self.check(CONFIG.replace(key + " = true\n", key + " = false\n"), valid=False)
            self.check(CONFIG.replace(key + " = true\n", ""), valid=False)
        for key in ("mnk_mode", "audio_mute", "vsync", "fullscreen_exclusive"):
            self.check(CONFIG.replace(key + " = false\n", key + " = true\n"), valid=False)
        self.check(CONFIG.replace("hulk_original_havok_catchup = false\n",
                                  "hulk_original_havok_catchup = true\n"), valid=False)
        self.check(CONFIG.replace("hulk_original_havok_catchup = false\n", ""), valid=False)
        self.check(CONFIG.replace("hulk_original_fog_distance_multiplier = 1\n",
                                  "hulk_original_fog_distance_multiplier = 2\n"), valid=False)
        self.check(CONFIG.replace("hulk_original_fog_distance_multiplier = 1\n", ""), valid=False)
        self.check(CONFIG.replace('hulk_bind_forward = "W"\n', ""), valid=False)
        self.check(CONFIG.replace("hulk_guest_swap_fps_cap = 0", "hulk_guest_swap_fps_cap = 30"), valid=False)

class EmbeddedSyncImportTests(unittest.TestCase):
    def test_embedded_imports_require_actual_audit_and_closed_inventory(self):
        from hulk_release_inventory import runtime_files
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "release.zip"
            with zipfile.ZipFile(path, "w") as archive:
                for name in runtime_files(True):
                    archive.writestr(name, CONFIG if name.endswith(".toml") else b"test")
            self.assertEqual(set(verify(path, embedded_guest_sync=True)), runtime_files(True))
            with patch("verify_hulk_release.shutil.which", return_value=None):
                with self.assertRaisesRegex(ValueError, "requires PE import"):
                    report_runtime_imports_in_zip(path, embedded_guest_sync=True)
            report = {
                "binaries": {"incredible_hulk.exe": {"rexruntime.dll": "app_local"},
                             "rexruntime.dll": {"kernel32.dll": "windows_system"}},
                "unresolved_external": [], "requires_system_vc_redist": [],
            }
            with patch("verify_hulk_release.shutil.which", return_value="dumpbin"):
                with patch("verify_hulk_release.audit_directory", return_value=report):
                    report_runtime_imports_in_zip(path, embedded_guest_sync=True)
                    report["unresolved_external"] = ["missing.dll"]
                    with self.assertRaisesRegex(ValueError, "unbundled non-system"):
                        report_runtime_imports_in_zip(path, embedded_guest_sync=True)
                    report["unresolved_external"] = []
                    report["binaries"]["rexruntime.dll"]["rexgpu-xenos.dll"] = "app_local"
                    with self.assertRaisesRegex(ValueError, "SDK GPU plugin"):
                        report_runtime_imports_in_zip(path, embedded_guest_sync=True)
                with patch("verify_hulk_release.audit_directory", side_effect=RuntimeError("dumpbin failed")):
                    with self.assertRaises(RuntimeError):
                        report_runtime_imports_in_zip(path, embedded_guest_sync=True)


class FinalPrivateReleaseTests(unittest.TestCase):
    def test_final_inventory_provenance_banks_and_portable_game_folder(self):
        source_sha, source_tree = 'a' * 40, 'b' * 40
        bank_name = 'eor_offline/test.bin'
        bank = b'bank'
        ui = b'ui'
        game_index = b'usa index fixture'
        game_arc = b'original archive fixture'
        digest = lambda data: hashlib.sha256(data).hexdigest()
        files = {name: CONFIG.encode() if name.endswith('.toml') else b'test'
                 for name in CORE}
        game_models = b'original models archive'
        game_textures = b'original textures archive'
        game_streams = b'original texture streams archive'
        game_datasets = b'original datasets archive'
        files.update({
            bank_name: bank,
            private_pack.PC_UI_PATH: ui,
            'Data/INDEX.IND': game_index,
            'Data/MODELS.ARC': game_models,
            'Data/TEXTURES.ARC': game_textures,
            'Data/TEXSTREA.ARC': game_streams,
            'Data/DATASETS.ARC': game_datasets,
            'Data/test.arc': game_arc,
        })
        manifest = {'schema': 1, 'source_commit': source_sha,
                    'source_tree': source_tree,
                    'runtime_status': 'development_build_not_gameplay_certified',
                    'files_sha256': {name: digest(data) for name, data in files.items()}}
        files['build_manifest.json'] = json.dumps(manifest).encode()
        with tempfile.TemporaryDirectory() as tmp, patch.multiple(
                private_pack, BANKS={bank_name: (len(bank), digest(bank))},
                PC_UI_SIZE=len(ui), PC_UI_SHA=digest(ui),
                USA_INDEX_SHA256=digest(game_index),
                USA_GAME_ARCHIVE_SHA256={
                    'models.arc': digest(game_models),
                    'textures.arc': digest(game_textures),
                    'datasets.arc': digest(game_datasets),
                },
                USA_TEXTURE_STREAM_SHA256=digest(game_streams)):
            path = Path(tmp) / 'final.zip'

            def write(entries):
                with zipfile.ZipFile(path, 'w') as archive:
                    for name, data in entries.items():
                        archive.writestr(name, data)

            write(files)
            self.assertEqual(set(private_pack.verify_final_release(path, source_sha, source_tree)),
                             set(files))

            # Old source archives may carry ReX, but the shipped NativePC
            # package must never retain that transitional runtime.
            legacy_source = {
                **files,
                'rexruntime.dll': b'legacy source-only runtime',
                'rexgpu-xenos.dll': b'legacy source-only Xenos GPU plugin',
            }
            legacy_manifest = {
                **manifest,
                'files_sha256': {
                    **manifest['files_sha256'],
                    'rexruntime.dll': digest(b'legacy source-only runtime'),
                    'rexgpu-xenos.dll': digest(b'legacy source-only Xenos GPU plugin'),
                },
            }
            legacy_source['build_manifest.json'] = json.dumps(legacy_manifest).encode()
            write(legacy_source)
            with self.assertRaisesRegex(ValueError, 'rexruntime.dll'):
                private_pack.verify_final_release(path, source_sha, source_tree)
            with self.assertRaisesRegex(ValueError, 'rexgpu-xenos.dll'):
                private_pack.verify_final_release(path, source_sha, source_tree)
            # Recovery may authenticate old transitional runtimes only to
            # extract the USA Data tree; the final NativePC inventory stays strict.
            self.assertEqual(
                set(private_pack.verify_final_release(
                    path, source_sha, source_tree, allow_legacy_runtime=True)),
                set(legacy_source),
            )

            # Earlier owner-private packages used assets/ instead of Data/.
            # The root spelling changes, but USA INDEX, provenance and every
            # file fingerprint remain mandatory.
            assets_files = {
                (name.replace('Data/', 'assets/', 1) if name.startswith('Data/') else name): data
                for name, data in files.items()
            }
            assets_manifest = {
                **manifest,
                'files_sha256': {
                    (name.replace('Data/', 'assets/', 1) if name.startswith('Data/') else name): digest(data)
                    for name, data in files.items() if name != 'build_manifest.json'
                },
            }
            assets_files['build_manifest.json'] = json.dumps(assets_manifest).encode()
            write(assets_files)
            self.assertEqual(
                set(private_pack.verify_final_release(path, source_sha, source_tree)),
                set(assets_files),
            )

            mixed_roots = {**files, 'assets/DATA/EXTRA.ARC': b'mixed root'}
            mixed_manifest = {
                **manifest,
                'files_sha256': {
                    **manifest['files_sha256'],
                    'assets/DATA/EXTRA.ARC': digest(b'mixed root'),
                },
            }
            mixed_roots['build_manifest.json'] = json.dumps(mixed_manifest).encode()
            write(mixed_roots)
            with self.assertRaisesRegex(ValueError, 'mixes Windows Data/ and legacy data roots'):
                private_pack.verify_final_release(path, source_sha, source_tree)

            # A reviewed native runtime DLL is permitted when explicitly
            # listed and authenticated, never through a wildcard SDK copy.
            native = 'hulk-native-service.dll'
            optional_files = {**files, native: b'native'}
            optional_manifest = {**manifest, 'files_sha256': {
                **manifest['files_sha256'], native: digest(b'native')}}
            optional_files['build_manifest.json'] = json.dumps(optional_manifest).encode()
            with patch.object(private_pack, 'OPTIONAL', {native}):
                write(optional_files)
                self.assertEqual(set(private_pack.verify_final_release(path, source_sha, source_tree)),
                                 set(optional_files))
            # A valid USA index alone cannot authorize an incomplete or split archive family.
            missing_stream = {
                name: data for name, data in files.items()
                if name != 'Data/TEXSTREA.ARC'
            }
            stream_archive_volume_only = dict(missing_stream)
            stream_archive_volume_only['Data/TEXSTREA.7z.001'] = b'archive volume, not an ARC'
            for broken in (missing_stream, stream_archive_volume_only):
                broken_manifest = {
                    **manifest,
                    'files_sha256': {
                        name: digest(data) for name, data in broken.items()
                        if name != 'build_manifest.json'
                    },
                }
                broken['build_manifest.json'] = json.dumps(broken_manifest).encode()
                write(broken)
                with self.assertRaisesRegex(ValueError, 'Original USA archive family'):
                    private_pack.verify_final_release(path, source_sha, source_tree)
            split_family = {**files, 'Data/Xenon/TEXSTREA.ARC': files['Data/TEXSTREA.ARC']}
            del split_family['Data/TEXSTREA.ARC']
            split_manifest = {
                **manifest,
                'files_sha256': {
                    name: digest(data) for name, data in split_family.items()
                    if name != 'build_manifest.json'
                },
            }
            split_family['build_manifest.json'] = json.dumps(split_manifest).encode()
            write(split_family)
            with self.assertRaisesRegex(ValueError, 'missing same-directory TEXSTREAMS.ARC'):
                private_pack.verify_final_release(path, source_sha, source_tree)
            write(files)
            with self.assertRaises(ValueError):
                private_pack.verify_final_release(path, 'c' * 40, source_tree)
            for altered in ({**files, 'sdk/tool.exe': b'tool'},
                            {**files, 'stale.dll': b'old'},
                            {**files, bank_name: b'fake'},
                            {n: d for n, d in files.items() if n != private_pack.PC_UI_PATH},
                            {**files, 'Data/../escape.arc': b'unsafe'},
                            {**files, 'Data/default.xex': b'xex'}):
                write(altered)
                with self.assertRaises(ValueError):
                    private_pack.verify_final_release(path, source_sha, source_tree)
            # A self-consistent manifest still cannot authorize a different USA index.
            changed_index = {**files, 'Data/INDEX.IND': b'wrong-index'}
            bad_manifest = {**manifest, 'files_sha256': {
                **manifest['files_sha256'], 'Data/INDEX.IND': digest(b'wrong-index')}}
            changed_index['build_manifest.json'] = json.dumps(bad_manifest).encode()
            write(changed_index)
            with self.assertRaisesRegex(ValueError, 'USA INDEX.IND fingerprint'):
                private_pack.verify_final_release(path, source_sha, source_tree)
            # Even a changed manifest cannot authorize unpinned bank bytes.
            changed = {**files, bank_name: b'fake'}
            bad = {**manifest, 'files_sha256': {**manifest['files_sha256'],
                                               bank_name: digest(b'fake')}}
            changed['build_manifest.json'] = json.dumps(bad).encode()
            write(changed)
            with self.assertRaisesRegex(ValueError, 'authenticated bank'):
                private_pack.verify_final_release(path, source_sha, source_tree)

    def test_original_game_install_requires_complete_pinned_same_directory_archive_family(self):
        index = b'USA index'
        models = b'MODELS'
        textures = b'TEXTURES'
        streams = b'TEXSTREAMS'
        datasets = b'DATASETS'
        digest = lambda value: hashlib.sha256(value).hexdigest()
        family = {
            'Data/INDEX.IND': digest(index),
            'Data/index(1).ind': digest(index),
            'Data/MODELS.ARC': digest(models),
            'Data/TEXTURES.ARC': digest(textures),
            'Data/TEXSTREA.ARC': digest(streams),
            'Data/DATASETS.ARC': digest(datasets),
        }
        with patch.multiple(
                private_pack,
                USA_INDEX_SHA256=digest(index),
                USA_GAME_ARCHIVE_SHA256={
                    'models.arc': digest(models),
                    'textures.arc': digest(textures),
                    'datasets.arc': digest(datasets),
                },
                USA_TEXTURE_STREAM_SHA256=digest(streams)):
            self.assertEqual(
                set(private_pack.verify_original_archive_family(family)),
                set(family),
            )
            localized_family = {
                'Data/USENGLISH/INDEX.IND': digest(index),
                'Data/MODELS.ARC': digest(models),
                'Data/TEXTURES.ARC': digest(textures),
                'Data/TEXSTREA.ARC': digest(streams),
                'Data/DATASETS.ARC': digest(datasets),
            }
            self.assertEqual(
                set(private_pack.verify_original_archive_family(localized_family)),
                set(localized_family),
            )
            missing = {name: value for name, value in family.items()
                       if name != 'Data/DATASETS.ARC'}
            with self.assertRaisesRegex(ValueError, 'missing same-directory DATASETS.ARC'):
                private_pack.verify_original_archive_family(missing)
            wrong = {**family, 'Data/TEXTURES.ARC': digest(b'wrong texture archive')}
            with self.assertRaisesRegex(ValueError, 'fingerprint mismatch: TEXTURES.ARC'):
                private_pack.verify_original_archive_family(wrong)
            split = {**family, 'Data/Xenon/TEXSTREA.ARC': family['Data/TEXSTREA.ARC']}
            del split['Data/TEXSTREA.ARC']
            with self.assertRaisesRegex(ValueError, 'missing same-directory TEXSTREAMS.ARC'):
                private_pack.verify_original_archive_family(split)

    def test_append_pipeline_stages_game_folder_and_manifest_without_flattening(self):
        source_sha, source_tree = 'a' * 40, 'b' * 40
        bank_name, bank, ui = 'eor_offline/test.bin', b'bank', b'ui'
        game_index = b'original USA index fixture'
        digest = lambda data: hashlib.sha256(data).hexdigest()
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            runtime_zip = root / 'runtime.zip'
            pack_zip = root / 'banks.zip'
            ui_file = root / 'HEORPCU1.bin'
            game_root = root / 'game'
            game_root.mkdir()
            (game_root / 'DATA').mkdir()
            (game_root / 'DATA' / 'INDEX.IND').write_bytes(game_index)
            game_models = b'original models archive'
            game_textures = b'original textures archive'
            game_streams = b'original texture streams archive'
            game_datasets = b'original datasets archive'
            (game_root / 'DATA' / 'MODELS.ARC').write_bytes(game_models)
            (game_root / 'DATA' / 'TEXTURES.ARC').write_bytes(game_textures)
            (game_root / 'DATA' / 'TEXSTREA.ARC').write_bytes(game_streams)
            (game_root / 'DATA' / 'DATASETS.ARC').write_bytes(game_datasets)
            (game_root / 'DATA' / 'test.arc').write_bytes(b'original archive fixture')
            ui_file.write_bytes(ui)
            with zipfile.ZipFile(runtime_zip, 'w') as archive:
                for name in CORE:
                    archive.writestr(name, CONFIG.encode() if name.endswith('.toml') else b'test')
            with zipfile.ZipFile(pack_zip, 'w') as archive:
                archive.writestr(bank_name, bank)
            with patch.multiple(
                    private_pack, BANKS={bank_name: (len(bank), digest(bank))},
                    PC_UI_SIZE=len(ui), PC_UI_SHA=digest(ui),
                    USA_INDEX_SHA256=digest(game_index),
                USA_GAME_ARCHIVE_SHA256={
                    'models.arc': digest(game_models),
                    'textures.arc': digest(game_textures),
                    'datasets.arc': digest(game_datasets),
                },
                USA_TEXTURE_STREAM_SHA256=digest(game_streams)):
                private_pack.append_private_pack(
                    runtime_zip, pack_zip, source_sha, source_tree, ui_file,
                    game_root=game_root)
                names = set(private_pack.verify_final_release(runtime_zip, source_sha, source_tree))
            self.assertIn('Data/INDEX.IND', names)
            self.assertNotIn('Data/default.xex', names)
            self.assertIn('Data/test.arc', names)
            self.assertIn(private_pack.PC_UI_PATH, names)
            self.assertIn('build_manifest.json', names)


if __name__ == "__main__":
    unittest.main()
