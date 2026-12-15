#!/usr/bin/env -S uv run --script
"""The Windows BETA MSI installer's packaging settings and release wiring (#3476).

    uv run python -m unittest ci/test_windows_msi.py

The MSI itself can only be built on Windows; the release's `windows_msi`
job builds, signs and round-trips it. These checks run anywhere: the CPack
per-generator file is evaluated by real CMake for both generators, and the
release workflow is checked to build, validate and publish the MSI.
"""

from __future__ import annotations

import importlib.util
import io
import shutil
import subprocess
import sys
import tempfile
import unittest
from contextlib import redirect_stdout
from pathlib import Path
from unittest.mock import patch

ROOT = Path(__file__).resolve().parent.parent
GENERATOR_CONFIG = ROOT / "cmake/windows/cpack-wix-generator.cmake"
RELEASE = ROOT / ".github/workflows/release-rust.yaml"

spec = importlib.util.spec_from_file_location("windows_msi", ROOT / "ci/windows_msi.py")
assert spec is not None and spec.loader is not None
windows_msi = importlib.util.module_from_spec(spec)
spec.loader.exec_module(windows_msi)


class GeneratorConfig(unittest.TestCase):
    def evaluate(self, generator: str) -> dict[str, str]:
        if not shutil.which("cmake"):
            self.skipTest("cmake is unavailable")
        with tempfile.TemporaryDirectory() as directory:
            script = Path(directory) / "probe.cmake"
            script.write_text(
                "set(CPACK_PACKAGE_NAME obs-studio)\n"
                "set(CPACK_PACKAGE_VERSION 32.1.0-beta2)\n"
                f"set(CPACK_GENERATOR {generator})\n"
                f'include("{GENERATOR_CONFIG.as_posix()}")\n'
                'message(STATUS "NAME=${CPACK_PACKAGE_NAME}")\n'
                'message(STATUS "VERSION=${CPACK_PACKAGE_VERSION}")\n'
                'message(STATUS "PRE=${CPACK_PRE_BUILD_SCRIPTS}")\n'
            )
            result = subprocess.run(
                ["cmake", "-P", str(script)], capture_output=True, text=True
            )
        self.assertEqual(result.returncode, 0, result.stderr)
        values = {}
        for line in (result.stdout + result.stderr).splitlines():
            key, _, value = line.removeprefix("-- ").partition("=")
            values[key] = value
        return values

    def test_msi_is_branded_beta_with_a_numeric_version_and_no_pdbs(self):
        values = self.evaluate("WIX")
        self.assertEqual(values["NAME"], "DRO-BS")
        self.assertEqual(values["VERSION"], "32.1.0")
        self.assertTrue(values["PRE"].endswith("cpack-wix-strip-pdb.cmake"))

    def test_portable_zip_is_unchanged(self):
        values = self.evaluate("ZIP")
        self.assertEqual(values["NAME"], "obs-studio")
        self.assertEqual(values["VERSION"], "32.1.0-beta2")
        self.assertEqual(values["PRE"], "")

    def test_pdb_strip_script_removes_only_pdbs(self):
        if not shutil.which("cmake"):
            self.skipTest("cmake is unavailable")
        with tempfile.TemporaryDirectory() as directory:
            stage = Path(directory)
            (stage / "bin/64bit").mkdir(parents=True)
            (stage / "bin/64bit/obs64.exe").write_text("exe")
            (stage / "bin/64bit/obs64.pdb").write_text("pdb")
            script = ROOT / "cmake/windows/cpack-wix-strip-pdb.cmake"
            subprocess.run(
                ["cmake", f"-DCPACK_TEMPORARY_DIRECTORY={stage}", "-P", str(script)],
                check=True,
            )
            self.assertTrue((stage / "bin/64bit/obs64.exe").exists())
            self.assertFalse((stage / "bin/64bit/obs64.pdb").exists())

    def test_windows_cpack_config_wires_the_wix_settings(self):
        text = (ROOT / "cmake/windows/cpackconfig.cmake").read_text()
        for needle in (
            "CPACK_PROJECT_CONFIG_FILE",
            "CPACK_WIX_UPGRADE_GUID",
            "CPACK_PACKAGE_EXECUTABLES obs64",
            "CPACK_CREATE_DESKTOP_LINKS obs64",
            "CPACK_WIX_ARCHITECTURE arm64",
            "set(CPACK_GENERATOR ZIP)",
        ):
            self.assertIn(needle, text)


class BrowserSourceFeature(unittest.TestCase):
    """The browser source is an installer feature a user can leave out."""

    def component_of(self, target: str) -> str:
        if not shutil.which("cmake"):
            self.skipTest("cmake is unavailable")
        helpers = (ROOT / "cmake/windows/helpers.cmake").read_text()
        start = helpers.index("function(_obs_install_component")
        function = helpers[start : helpers.index("endfunction()", start) + len("endfunction()")]
        with tempfile.TemporaryDirectory() as directory:
            script = Path(directory) / "probe.cmake"
            script.write_text(
                function + f'\n_obs_install_component({target} c)\nmessage(NOTICE "${{c}}")\n'
            )
            done = subprocess.run(
                ["cmake", "-P", str(script)], check=True, capture_output=True, text=True
            )
        return done.stderr.strip()

    def test_browser_targets_are_their_own_component(self):
        self.assertEqual(self.component_of("obs-browser"), "BrowserSource")
        self.assertEqual(self.component_of("obs-browser-helper"), "BrowserSource")
        self.assertEqual(self.component_of("obs-ffmpeg"), "Runtime")
        self.assertEqual(self.component_of("obs-browser-extra"), "Runtime")

    def test_shared_library_dlls_install_with_their_component(self):
        # A shared library's DLL is its RUNTIME artifact on Windows. Without a
        # COMPONENT it fell into CMake's "Unspecified", which the MSI does not
        # pack: the installed DRO-BS had no obs.dll, obs-frontend-api.dll or
        # w32-pthreads.dll and could not start.
        helpers = (ROOT / "cmake/windows/helpers.cmake").read_text()
        install_function = helpers.index("function(_target_install_obs")
        start = helpers.index("elseif(target_type STREQUAL SHARED_LIBRARY)", install_function)
        branch = helpers[start : helpers.index("elseif(target_type STREQUAL MODULE_LIBRARY)", start)]
        runtime = next(line for line in branch.splitlines() if "RUNTIME DESTINATION" in line)
        self.assertIn("COMPONENT ${_obs_component}", runtime)

    def test_chromium_files_install_with_the_browser_source(self):
        helpers = (ROOT / "cmake/windows/helpers.cmake").read_text()
        start = helpers.index("elseif(${target} STREQUAL obs-browser)")
        branch = helpers[start : helpers.index("/PDBALTPATH", start)]
        self.assertNotIn("COMPONENT Runtime", branch)
        self.assertEqual(branch.count("COMPONENT BrowserSource"), 2)

    def test_installer_offers_the_feature(self):
        config = (ROOT / "cmake/windows/cpackconfig.cmake").read_text()
        wix = (ROOT / "cmake/windows/cpack-wix-generator.cmake").read_text()
        self.assertIn("cpack_add_component(\n  Runtime", config)
        runtime = config.split("cpack_add_component(\n  Runtime", 1)[1].split(")", 1)[0]
        self.assertIn("REQUIRED", runtime)
        browser = config.split("cpack_add_component(\n  BrowserSource", 1)[1].split(")", 1)[0]
        self.assertNotIn("REQUIRED", browser)
        self.assertNotIn("DISABLED", browser)
        self.assertLess(config.index("include(CPack)"), config.index("cpack_add_component"))
        self.assertIn("set(CPACK_WIX_UI_REF WixUI_FeatureTree)", wix)

    def test_msi_packs_every_feature(self):
        # CPack records the component list when include(CPack) runs, in
        # defaults.cmake, before any plugin installs: the MSI got only
        # Runtime and no browser source at all. The WIX config names both.
        if not shutil.which("cmake"):
            self.skipTest("cmake is unavailable")
        wix = ROOT / "cmake/windows/cpack-wix-generator.cmake"
        with tempfile.TemporaryDirectory() as directory:
            probe = Path(directory) / "probe.cmake"
            probe.write_text(
                'set(CPACK_GENERATOR WIX)\nset(CPACK_PACKAGE_VERSION "33.0.0")\n'
                f'set(CPACK_COMPONENTS_ALL Runtime)\ninclude("{wix.as_posix()}")\n'
                'message(NOTICE "${CPACK_COMPONENTS_ALL}")\n'
            )
            done = subprocess.run(
                ["cmake", "-P", str(probe)], check=True, capture_output=True, text=True
            )
        self.assertEqual(done.stderr.strip().split(";"), ["Runtime", "BrowserSource"])

    def test_msi_is_branded_drobs(self):
        # The MSI was named obs-studio-33.0.0-windows-x64.msi and Add/Remove
        # Programs listed its publisher as https://www.obsproject.com, though
        # DRO-BS is an independent fork, not affiliated with the OBS Project.
        if not shutil.which("cmake"):
            self.skipTest("cmake is unavailable")
        wix = ROOT / "cmake/windows/cpack-wix-generator.cmake"
        with tempfile.TemporaryDirectory() as directory:
            probe = Path(directory) / "probe.cmake"
            probe.write_text(
                'set(CPACK_GENERATOR WIX)\nset(CPACK_PACKAGE_VERSION "33.0.0")\n'
                'set(CPACK_PACKAGE_NAME obs-studio)\nset(CPACK_WIX_ARCHITECTURE x64)\n'
                'set(CPACK_PACKAGE_VENDOR "https://www.obsproject.com")\n'
                'set(CPACK_PACKAGE_FILE_NAME obs-studio-33.0.0-windows-x64)\n'
                f'include("{wix.as_posix()}")\n'
                'message(NOTICE "${CPACK_PACKAGE_FILE_NAME}|${CPACK_PACKAGE_VENDOR}")\n'
            )
            done = subprocess.run(
                ["cmake", "-P", str(probe)], check=True, capture_output=True, text=True
            )
        file_name, vendor = done.stderr.strip().split("|")
        self.assertEqual(file_name, "DRO-BS-windows-x64-setup")
        self.assertEqual(vendor, "DRO-BS")

    def wix_probe(self, setup: str, report: str) -> str:
        if not shutil.which("cmake"):
            self.skipTest("cmake is unavailable")
        wix = ROOT / "cmake/windows/cpack-wix-generator.cmake"
        with tempfile.TemporaryDirectory() as directory:
            probe = Path(directory) / "probe.cmake"
            probe.write_text(
                'set(CPACK_GENERATOR WIX)\nset(CPACK_PACKAGE_VERSION "33.0.0")\n'
                f'{setup}\ninclude("{wix.as_posix()}")\nmessage(NOTICE "{report}")\n'
            )
            done = subprocess.run(
                ["cmake", "-P", str(probe)], check=True, capture_output=True, text=True
            )
        return done.stderr.strip()

    def test_release_msi_carries_the_drobs_version(self):
        # Add/Remove Programs showed 33.0.0, the OBS base version, for every
        # DRO-BS release. A release MSI carries the DRO-BS version; a test
        # build, with none, keeps the base version.
        release = self.wix_probe('set(CPACK_DROBS_VERSION "1.1.0-beta.2")', "${CPACK_PACKAGE_VERSION}")
        self.assertEqual(release, "1.1.0")
        test = self.wix_probe('set(CPACK_DROBS_VERSION "")', "${CPACK_PACKAGE_VERSION}")
        self.assertEqual(test, "33.0.0")

    def test_drobs_msi_replaces_any_installed_version(self):
        # Installs before 1.1.0 carry ProductVersion 33.0.0, so 1.1.0 looks
        # older: the stock template's DowngradeErrorMessage would refuse to
        # install. The DRO-BS template allows the downgrade instead.
        if not shutil.which("cmake"):
            self.skipTest("cmake is unavailable")
        helper = ROOT / "cmake/windows/cpack-wix-template.cmake"
        with tempfile.TemporaryDirectory() as directory:
            out = Path(directory) / "WIX.template.in"
            probe = Path(directory) / "probe.cmake"
            probe.write_text(
                f'include("{helper.as_posix()}")\n'
                f'drobs_wix_template("{out.as_posix()}")\n'
            )
            subprocess.run(["cmake", "-P", str(probe)], check=True, capture_output=True, text=True)
            template = out.read_text()
        self.assertIn('AllowDowngrades="yes"', template)
        self.assertNotIn("DowngradeErrorMessage", template)
        self.assertNotIn("AllowSameVersionUpgrades", template)
        self.assertIn("<MajorUpgrade", template)

    def test_msi_skips_the_restore_point(self):
        # Windows makes a System Restore point before an MSI copies any
        # file: minutes on a slow disk with the progress bar still empty.
        # MSIFASTINSTALL=1 skips it (DRO-BS targets low-end PCs).
        if not shutil.which("cmake"):
            self.skipTest("cmake is unavailable")
        wix = ROOT / "cmake/windows/cpack-wix-generator.cmake"
        with tempfile.TemporaryDirectory() as directory:
            probe = Path(directory) / "probe.cmake"
            probe.write_text(
                'set(CPACK_GENERATOR WIX)\nset(CPACK_PACKAGE_VERSION "33.0.0")\n'
                f'include("{wix.as_posix()}")\n'
                'message(NOTICE "${CPACK_WIX_PROPERTY_MSIFASTINSTALL}")\n'
            )
            done = subprocess.run(
                ["cmake", "-P", str(probe)], check=True, capture_output=True, text=True
            )
        self.assertEqual(done.stderr.strip(), "1")


class UnspecifiedComponent(unittest.TestCase):
    """`build` refuses to make an MSI that would leave files out."""

    def build(self, stray: bool) -> tuple[int, list[list[str]]]:
        calls: list[list[str]] = []

        def run(command: list[str], cwd: Path | None = None) -> int:
            calls.append(command)
            if "--component" in command and stray:
                prefix = Path(command[command.index("--prefix") + 1])
                (prefix / "bin/64bit").mkdir(parents=True, exist_ok=True)
                (prefix / "bin/64bit/obs.dll").write_bytes(b"MZ")
            return 0

        with tempfile.TemporaryDirectory() as directory:
            Path(directory, "x.msi").write_bytes(b"")
            arguments = windows_msi.argparse.Namespace(build_dir=directory, config="RelWithDebInfo")
            with patch.object(windows_msi, "run", run), patch.object(
                windows_msi, "find_msi", lambda build_dir: Path(build_dir, "x.msi")
            ), redirect_stdout(io.StringIO()):
                code = windows_msi.build(arguments)
        return code, calls

    def test_files_outside_every_component_stop_the_build(self):
        code, calls = self.build(stray=True)
        self.assertEqual(code, 1)
        self.assertFalse(any(c[:2] == ["cpack", "-G"] for c in calls))

    def test_a_clean_tree_builds_the_msi(self):
        code, calls = self.build(stray=False)
        self.assertEqual(code, 0)
        install = next(c for c in calls if "--component" in c)
        self.assertEqual(install[install.index("--component") + 1], "Unspecified")
        self.assertTrue(any(c[:3] == ["cpack", "-G", "WIX"] for c in calls))


class Signature(unittest.TestCase):
    def test_probe_returns_signature_status(self):
        for status in ("Valid", "NotSigned"):
            with (
                self.subTest(status=status),
                patch.object(
                    windows_msi.subprocess,
                    "run",
                    return_value=subprocess.CompletedProcess([], 0, status + "\n", ""),
                ),
            ):
                self.assertEqual(
                    windows_msi.signature_status(Path("probe.msi")), status
                )

    # A pwsh (PowerShell 7) step shell exports its own PSModulePath; a
    # Windows PowerShell 5.1 child that inherits it cannot autoload
    # Microsoft.PowerShell.Security (CouldNotAutoloadMatchingModule).
    PS7_ENVIRON = {
        "SystemRoot": r"C:\Windows",
        "ProgramFiles": r"C:\Program Files",
        "USERPROFILE": r"C:\Users\runneradmin",
        "PSModulePath": ";".join(
            [
                r"C:\Users\runneradmin\Documents\PowerShell\Modules",
                r"C:\Program Files\PowerShell\Modules",
                r"c:\program files\powershell\7\Modules",
                r"C:\Modules\az_12.1.0",
            ]
        ),
    }

    def test_probe_uses_a_windows_powershell_module_path_under_pwsh(self):
        with (
            patch.object(
                windows_msi.subprocess,
                "run",
                return_value=subprocess.CompletedProcess([], 0, "Valid\n", ""),
            ) as run,
            patch.dict(windows_msi.os.environ, self.PS7_ENVIRON, clear=True),
        ):
            windows_msi.signature_status(Path("probe.msi"))
        command = run.call_args.args[0]
        self.assertEqual(
            command[0], r"C:\Windows\System32\WindowsPowerShell\v1.0\powershell.exe"
        )
        self.assertIn("Import-Module Microsoft.PowerShell.Security", command[-1])
        paths = run.call_args.kwargs["env"]["PSModulePath"].split(";")
        self.assertIn(r"C:\Windows\System32\WindowsPowerShell\v1.0\Modules", paths)
        self.assertIn(r"C:\Program Files\WindowsPowerShell\Modules", paths)
        self.assertIn(r"C:\Modules\az_12.1.0", paths)
        self.assertFalse([p for p in paths if "\\powershell\\" in p.lower()], paths)

    def test_scheduled_probe_failure_reports_diagnostics_and_stops(self):
        for required in (False, True):
            with (
                self.subTest(required=required),
                patch.object(
                    windows_msi.subprocess,
                    "run",
                    return_value=subprocess.CompletedProcess(
                        [],
                        1,
                        "provider diagnostic\n",
                        "Get-AuthenticodeSignature: Access denied\n",
                    ),
                ),
                patch.object(windows_msi, "_install") as install,
            ):
                output = io.StringIO()
                arguments = ["roundtrip", "--msi", "scheduled.msi"]
                if required:
                    arguments.append("--require-signature")
                with redirect_stdout(output):
                    self.assertEqual(windows_msi.main(arguments), 1)
                diagnostic = output.getvalue()
                self.assertIn("Get-AuthenticodeSignature failed", diagnostic)
                self.assertIn("PowerShell exit code 1", diagnostic)
                self.assertIn(
                    "stderr: Get-AuthenticodeSignature: Access denied", diagnostic
                )
                self.assertIn("stdout: provider diagnostic", diagnostic)
                self.assertIn("scheduled.msi", diagnostic)
                self.assertNotIn("returned NotSigned", diagnostic)
                install.assert_not_called()

    def test_valid_always_passes(self):
        self.assertIsNone(windows_msi.check_signature("Valid", required=True))

    def test_unsigned_fails_only_when_required(self):
        self.assertIsNone(windows_msi.check_signature("NotSigned", required=False))
        self.assertIsNotNone(windows_msi.check_signature("NotSigned", required=True))

    def test_a_bad_signature_always_fails(self):
        for status in ("HashMismatch", "NotTrusted", "UnknownError"):
            self.assertIsNotNone(windows_msi.check_signature(status, required=False))


class MsiExecution(unittest.TestCase):
    def test_timeout_classifies_log_state_and_preserves_evidence(self):
        for data, state, expected in (
            (None, "ABSENT", 121),
            (b"", "EMPTY", 122),
            ("Action start: blocked".encode("utf-16"), "WRITTEN", 124),
        ):
            with self.subTest(state=state), tempfile.TemporaryDirectory() as directory:
                log = Path(directory) / "install.log"
                if data is not None:
                    log.write_bytes(data)
                with patch.object(
                    windows_msi.subprocess,
                    "run",
                    side_effect=subprocess.TimeoutExpired("msiexec", 300),
                ):
                    output = io.StringIO()
                    with redirect_stdout(output):
                        code = windows_msi.run_msi(["msiexec"], log)
                self.assertEqual(code, expected)
                self.assertIn(f"TIMEOUT_LOG_{state}", output.getvalue())
                self.assertIn(
                    f"TIMEOUT_LOG_{state}",
                    log.with_suffix(".diagnostic.txt").read_text(encoding="utf-8"),
                )

    def test_bom_logs_are_safe_on_a_strict_windows_console(self):
        for encoding in ("utf-16", "utf-16-be", "utf-8-sig"):
            with (
                self.subTest(encoding=encoding),
                tempfile.TemporaryDirectory() as directory,
            ):
                log = Path(directory) / "uninstall.log"
                data = "Installer detail: camera \u6444\u50cf\u5934".encode(encoding)
                if encoding == "utf-16-be":
                    data = b"\xfe\xff" + data
                log.write_bytes(data)
                raw = io.BytesIO()
                console = io.TextIOWrapper(raw, encoding="cp1252", errors="strict")
                with redirect_stdout(console):
                    windows_msi.msi_log_tail(log)
                console.flush()
                text = raw.getvalue().decode("cp1252")
                self.assertIn("Installer detail: camera", text)
                self.assertNotIn("\ufeff", text)
                self.assertNotIn("\x00", text)

    def test_broken_console_does_not_mask_installer_failure(self):
        with tempfile.TemporaryDirectory() as directory:
            log = Path(directory) / "install.log"
            log.write_text("failure", encoding="utf-16")
            with patch.object(
                windows_msi.sys.stdout, "write", side_effect=OSError("closed pipe")
            ):
                windows_msi.msi_log_tail(log)

    def test_install_quotes_the_property_value_for_the_msi_parser(self):
        with patch.object(windows_msi, "run_msi", return_value=0) as run:
            windows_msi._install(
                Path("signed package.msi"), Path("Chosen Dir"), Path("logs")
            )
        command = run.call_args.args[0]
        self.assertIsInstance(command, str)
        self.assertIn('INSTALL_ROOT="Chosen Dir"', command)
        self.assertNotIn('"INSTALL_ROOT=', command)

    def test_roundtrip_preserves_install_failure_classification(self):
        with (
            tempfile.TemporaryDirectory() as directory,
            patch.object(windows_msi, "signature_status", return_value="Valid"),
            patch.object(windows_msi, "_install", return_value=121),
            patch.object(windows_msi, "_uninstall", return_value=1605),
            redirect_stdout(io.StringIO()),
        ):
            self.assertEqual(
                windows_msi.main(
                    ["roundtrip", "--msi", "signed.msi", "--log-dir", directory]
                ),
                121,
            )

    def test_exit_codes_are_classified(self):
        for code, expected in ((0, 0), (3010, 0), (1603, 1603)):
            with self.subTest(code=code), tempfile.TemporaryDirectory() as directory:
                logs = Path(directory)
                (logs / "install.log").write_text(
                    "MSI failure detail", encoding="utf-16"
                )
                with patch.object(
                    windows_msi.subprocess,
                    "run",
                    return_value=subprocess.CompletedProcess([], code),
                ) as run:
                    output = io.StringIO()
                    with redirect_stdout(output):
                        result = windows_msi._install(
                            Path("signed.msi"), Path("Chosen Dir"), logs
                        )
                    self.assertEqual(result, expected)
                    self.assertGreater(run.call_args.kwargs["timeout"], 0)
                    self.assertIn(f"exit code {code}", output.getvalue())
                    if code == 1603:
                        self.assertIn("MSI failure detail", output.getvalue())

    def test_hang_is_bounded_and_prints_utf16_log_tail(self):
        with tempfile.TemporaryDirectory() as directory:
            logs = Path(directory)
            (logs / "install.log").write_text(
                "Action start: blocked custom action", encoding="utf-16"
            )
            with patch.object(
                windows_msi.subprocess,
                "run",
                side_effect=subprocess.TimeoutExpired("msiexec", 300),
            ):
                output = io.StringIO()
                with redirect_stdout(output):
                    self.assertNotEqual(
                        windows_msi._install(
                            Path("signed.msi"), Path("Chosen Dir"), logs
                        ),
                        0,
                    )
                self.assertIn("timed out", output.getvalue())
                self.assertIn("Action start: blocked custom action", output.getvalue())

    def test_logs_are_uploaded_on_every_conclusion(self):
        job = (
            RELEASE.read_text()
            .split("\n  windows_msi:\n", 1)[1]
            .split("\n  macos_smoke:", 1)[0]
        )
        upload = job.split("- uses: actions/upload-artifact@", 1)[1]
        self.assertIn("if: always()", upload)


class CommandLine(unittest.TestCase):
    """The release runs `windows_msi.py build|roundtrip`; a script that never
    dispatches them exits 0 having done nothing (release run 41509343216:
    `expected one MSI, found 0`)."""

    def invoke(self, *arguments: str) -> subprocess.CompletedProcess[str]:
        return subprocess.run(
            [sys.executable, str(ROOT / "ci/windows_msi.py"), *arguments],
            capture_output=True,
            text=True,
        )

    def test_no_subcommand_is_an_error(self):
        self.assertNotEqual(self.invoke().returncode, 0)

    def test_every_subcommand_parses(self):
        for command in ("build", "sign", "roundtrip"):
            result = self.invoke(command, "--help")
            self.assertEqual(result.returncode, 0, result.stderr)
            self.assertIn("usage", result.stdout)

    def test_build_without_a_build_dir_is_an_error(self):
        self.assertNotEqual(self.invoke("build").returncode, 0)


class ReleaseWiring(unittest.TestCase):
    def test_release_builds_round_trips_and_publishes_the_msi(self):
        text = RELEASE.read_text()
        self.assertIn("ci/windows_msi.py build", text)
        # The MSI is built before the Azure signing catalog, which picks it up.
        self.assertLess(
            text.index("ci/windows_msi.py build"),
            text.index("- name: Prepare Windows signing catalog"),
        )
        self.assertIn("build_${{ matrix.target }}/*.msi", text)
        self.assertNotIn("WINDOWS_SIGNING_PFX", text)
        self.assertIn("ci/windows_msi.py roundtrip", text)
        self.assertIn("windows-$env:TARGET.msi", text)
        release_needs = (
            text.split("\n  release:\n", 1)[1].split("needs:", 1)[1].splitlines()[0]
        )
        self.assertIn("windows_msi", release_needs)


if __name__ == "__main__":
    unittest.main()
