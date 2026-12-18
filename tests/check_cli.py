"""Exercise the actual CLI linked with offline_socket.cpp; never load local settings."""
import json
import os
import re
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

BINARY = Path(sys.argv.pop(1)).resolve()
TAGS = Path(__file__).resolve().parents[1] / "e3dcset.tags"
CONFIG = Path(__file__).with_name("fixture.config").read_text()


class Offline(unittest.TestCase):
    def cli(self, args, mode="normal", expected=0, config=CONFIG, tags=None, overrides=None):
        with tempfile.TemporaryDirectory() as d:
            Path(d, "e3dcset.config").write_text(config)
            Path(d, "e3dcset.tags").write_text(TAGS.read_text() if tags is None else tags)
            env = {k: v for k, v in os.environ.items() if not k.startswith("E3DC_")}
            env.update(overrides or {})
            p = subprocess.run([BINARY, *args.split()], cwd=d, timeout=9,
                               env=dict(env, SCENARIO=mode, TZ="Europe/Berlin"),
                               capture_output=True, text=True)
        self.assertNotIn("LOOP", p.stderr)
        self.assertNotIn("Sanitizer", p.stderr)
        self.assertNotIn("runtime error:", p.stderr)
        self.assertEqual(p.returncode, expected, p.stdout + p.stderr)
        if expected:
            self.assertTrue(any(not x.startswith(("CONNECT", "SEND ")) for x in p.stderr.splitlines()))
        return p

    def test_validation_before_connect(self):
        for args in ("-i 0 -c 10", "-i 1 -r EMS_POWER_PV", "-c 1 -c 2", "-l -c 0", "-c foo", "-c 123oops", "-d -1", "-e 4294967296",
                     "-E nan", "-E inf", "-E rubbish", "-E -3", "-m 1.5",
                     "-i 65536 -r BAT_REQ_ASOC", "-r 0x01000001junk",
                     "-a -c 0", "-d 0 -a", "-m 0 -e 0", "-m 0 -r EMS_POWER_PV",
                     "-E 1 -c 30", "-E 1 -e 0", "-d 0 -E 1 -c 0", "-E 10000 -d 0 -a",
                     "-a -E 4000 -r EMS_BAT_SOC", "-H day -E 0", "-m 0 -E 10",
                     "-j -d 0", "--info -a", "-H day --raw -j", "--interval 5 -a",
                     "-w -a", "--watch -E 0", "-r EMS_POWER_PV -w --interval 0",
                     "-r BAT_REQ_ASOC -i 0 -b 1", "-H day --raw --raw-local", "-r EMS_POWER_PV --raw", "-H day -D 2025-02-29",
                     "-H day -D 2024-01-01abc", "-H year -D 2025-13-01",
                     "-H day -r EMS_BAT_SOC", "-q -c 2000", "-c 3001", "-l 10"):
            with self.subTest(args=args):
                self.assertNotIn("CONNECT", self.cli(args, expected=1).stderr)

    def test_config(self):
        for bad in ("server_port = abc", "server_port = 65536", "MIN_LEISTUNG = 4000",
                    "MAX_LEISTUNG = -1", "server_ip = not-a-valid-address-to-use",
                    "aes_password = " + "x" * 128):
            with self.subTest(field=bad.split()[0]):
                result = self.cli("-c 0", expected=1, config=re.sub(
                    r"(?m)^" + bad.split()[0] + r" = .*", bad, CONFIG))
                self.assertNotIn("CONNECT", result.stderr)
                self.assertNotIn("x"*20, result.stderr)
        for cfg in [CONFIG + "debug = 1\n", CONFIG.replace("server_port = 5033", "server_port = 0"),
                    CONFIG.replace("e3dc_user = fixture", ""), CONFIG.replace("MIN_LEISTUNG = 0", "")]:
            self.assertNotIn("CONNECT", self.cli("-c 1", config=cfg, expected=1).stderr)
        compact = CONFIG.replace(" = ", "=").replace("\n", "\r\n")
        self.assertEqual(self.cli("-r EMS_POWER_PV -q", config=compact).stdout, "420\n")

    def test_settings_precedence(self):
        args = "-r EMS_POWER_PV -q"
        keys = {"E3DC_USER": "e3dc_user", "E3DC_PASSWORD": "e3dc_password",
                "E3DC_AES_PASSWORD": "aes_password"}
        # The simulated peer expects the same synthetic identity and key in all cases.
        for env_name, key in keys.items():
            entry = key + " = fixture"
            with self.subTest(field=key):
                for replacement in ["", key + " =", key + " = other-fixture"]:
                    alternate = CONFIG.replace(entry, replacement)
                    out = self.cli(args, config=alternate, overrides={env_name: "fixture"})
                    self.assertEqual(out.stdout, "420\n")
                    self.assertNotIn("fixture", out.stderr)
                self.cli(args, overrides={env_name: ""})
                for value in ["", "x"*128]:
                    fail = self.cli(args, config=CONFIG.replace(entry, ""), expected=1,
                                    overrides={env_name: value})
                    self.assertNotIn("CONNECT", fail.stderr)
                    self.assertNotIn("x"*20, fail.stderr)
        only_env = re.sub(r"(?m)^\w+ = fixture$", "", CONFIG)
        out = self.cli(args, config=only_env.replace("debug = 0", "debug = 1"),
                       overrides={k: "fixture" for k in keys})
        self.assertNotIn("fixture", out.stdout + out.stderr)

    def test_public_template(self):
        template = (TAGS.parent / "e3dcset.config.example").read_text()
        for key in ["e3dc_user", "e3dc_password", "aes_password"]:
            self.assertRegex(template, rf"(?m)^{key}[ \t]*=[ \t]*$")
        args = "-r EMS_POWER_PV -q"
        self.assertNotIn("CONNECT", self.cli(args, config=template, expected=1).stderr)
        values = {k: "fixture" for k in ["E3DC_USER", "E3DC_PASSWORD", "E3DC_AES_PASSWORD"]}
        self.assertEqual(self.cli(args, config=template, overrides=values).stdout, "420\n")

    def test_help_and_watch(self):
        for flag in ["--help", "-h"]:
            info = self.cli(flag)
            self.assertIn("--raw-local", info.stdout)
            self.assertNotIn("CONNECT", info.stderr)
        result = self.cli("-r EMS_POWER_PV --watch --interval 1 -j", "watch-stop", 1)
        self.assertEqual(json.loads(result.stdout)["value"], 420)
        self.assertEqual(result.stderr.count("SEND "), 3)

    def test_list(self):
        self.assertIn("SYS_REQ_IS_SYSTEM_REBOOTING", self.cli("-l 9").stdout)
        self.assertIn("EMS_POWER_PV", self.cli("-l 1").stdout)
        self.assertEqual(self.cli("-l").stdout, self.cli("-l 0").stdout)
        self.assertIn("SYS_REQ_IS_SYSTEM_REBOOTING", self.cli("-l 9", tags=
            "[SYS]\nSYS_REQ_IS_SYSTEM_REBOOTING = 0x0C000002 # Status\n").stdout)
        self.assertIn("BAT_REQ_RSOC", self.cli("-l 2").stdout)
        self.assertIn("--raw", self.cli("", expected=1).stderr)

    def test_read(self):
        for mode, output in [("normal","420\n"), ("fragment","420\n"), ("two","420\n421\n")]:
            with self.subTest(mode=mode):
                r = self.cli("-r EMS_POWER_PV -q", mode)
                self.assertEqual(r.stdout, output)
                self.assertEqual(r.stderr.count("SEND "), 2)

    def test_status(self):
        for mode in ("denied", "auth-timeout", "wrong-tag", "recv-error", "empty", "send-error", "closed", "timeout", "device-error"):
            with self.subTest(mode=mode):
                r = self.cli("-r EMS_POWER_PV -q", mode, 1)
                self.assertFalse(r.stdout)
                if mode == "device-error":
                    self.assertIn("nicht verfügbar", r.stderr)
                self.assertEqual(r.stderr.count("SEND "), 1 if mode in ("denied", "send-error", "auth-timeout") else 2)

    def test_control(self):
        self.cli("-c 0")
        self.cli("-e 0")
        for args, mode in [("-e 5","rejected"), ("-c 0","different"),
                           ("-c 0","power-error"), ("-c 0","timeout")]:
            with self.subTest(mode=mode):
                self.assertEqual(self.cli(args, mode, 1).stderr.count("SEND "), 2)

    def test_acknowledgements(self):
        for args in ["-a", "-d 1", "-c 2400 -d 1 -e 5000", "-E 2600.5", "-E 0"]:
            with self.subTest(args=args):
                self.assertEqual(self.cli(args).stderr.count("SEND "), 2)
        for args, mode in [("-c 2400 -d 1 -e 5000","partial"), ("-a","different"),
                           ("-d 0","different"), ("-E 2600","different"), ("-E 0","empty-ep"),
                           ("-e 1","timeout"), ("-c 1","wrong-tag"), ("-c 2","empty-power")]:
            with self.subTest(args=args, mode=mode):
                self.assertEqual(self.cli(args, mode, 1).stderr.count("SEND "), 2)

    def test_script_output(self):
        cfg = CONFIG.replace("debug = 0", "debug = 1")
        for tag in ["ems_power_pv", "0x01000001", "16777217"]:
            result = self.cli("-q -r " + tag, config=cfg)
            self.assertEqual(result.stdout, "420\n")
            self.assertNotIn("fixture", result.stderr)
        self.assertNotIn("CONNECT", self.cli("-r unknown", expected=1).stderr)
        self.assertNotIn("CONNECT", self.cli("-r 0x01800001", expected=1).stderr)
        self.assertEqual(self.cli("-r BAT_REQ_ASOC -i 1 -q", "battery").stdout, "95.00\n")
        self.cli("-r BAT_REQ_ASOC", "missing", 1)
        self.cli("-r BAT_REQ_ASOC -i 1 -q", "wrong-battery", 1)

    def test_modules(self):
        self.assertEqual(self.cli("-m 0").stderr.count("SEND "), 4)
        self.cli("-r BAT_REQ_ASOC -q", "missing", 1)
        self.assertEqual(self.cli("-m 0", "zero").stderr.count("SEND "), 2)
        self.assertEqual(self.cli("-m 0", "direct").stderr.count("SEND "), 4)
        self.assertIn("Zellblock #1", self.cli("-m 0", "index32").stdout)
        for mode in ("dcb-error", "index32-bad", "no-progress", "wrong-index", "nested-error"):
            with self.subTest(mode=mode):
                self.assertEqual(self.cli("-m 0", mode, 1).stderr.count("SEND "), 3)

    def test_history_bounds(self):
        r = self.cli("-H day -D 2026-03-29 --raw", "excess", 1)
        self.assertNotIn("1774822500,", r.stdout)
        self.assertEqual(len(r.stdout.splitlines()), 94)  # header + initial point + 92 intervals
        for day, points in [("2026-03-29", 93), ("2026-10-25", 101), ("2026-12-16", 97)]:
            with self.subTest(date=day):
                out = self.cli(f"-H day -D {day} --raw-unix", "boundary").stdout
                times = [int(line.split(",")[0]) for line in out.splitlines()[1:]]
                self.assertEqual(len(times), points)
                self.assertTrue(all(b - a == 900 for a, b in zip(times, times[1:])))
                if day == "2026-12-16":
                    self.assertEqual((times[0], times[-1]), (1797375600, 1797462000))
        self.assertEqual(self.cli("-H day --raw", "double-history").stdout.count("timestamp,"), 1)

    def test_energylink_controls(self):
        for args, limits, wh in [("-d 0 -E 10000", 1, 10000), ("-a -E 4000", 0, 4000)]:
            for mode in ("normal", "split", "partial", "no-reserve", "power-error", "wrong-ep", "timeout"):
                with self.subTest(args=args, mode=mode):
                    good = mode in ("normal", "split")
                    log = self.cli(args, mode, 0 if good else 1).stderr
                    self.assertEqual(log.count("SEND "), 2)
                    if good:
                        self.assertIn(f"LIMITS {limits}\n", log)
                        self.assertIn(f"RESERVE {wh}.0\n", log)
                        if limits:
                            self.assertIn("POWER 01000102 0\n", log)
                        else:
                            self.assertNotIn("POWER ", log)
        for args in ["-d 0", "-a", "-c 2000", "-E 10000", "-E 4000", "-e 1000"]:
            with self.subTest(args=args):
                self.cli(args)

    def test_energylink_history(self):
        for period, name, interval, first, last in [
            ("day", "Tag", "15 Minuten", "16.12.2026", "16.12.2026"),
            ("week", "Woche", "1 Stunde", "14.12.2026", "20.12.2026"),
            ("month", "Monat", "1 Tag", "01.12.2026", "31.12.2026"),
            ("year", "Jahr", "1 Woche", "01.01.2026", "31.12.2026"),
        ]:
            with self.subTest(period=period):
                for date in ["", "-D 2026-12-16"]:
                    data = json.loads(self.cli(f"-H {period} {date} -j", "history").stdout)
                    for field in ("start_date", "end_date"):
                        self.assertRegex(data[field], r"^\d{2}\.\d{2}\.\d{4}$")
                    self.assertEqual(data, dict(type=name, interval=interval,
                        start_date=first if date else data["start_date"], end_date=last if date else data["end_date"],
                        pv_production_kwh=3.76, battery_charge_kwh=7.61, battery_discharge_kwh=7.02,
                        grid_import_kwh=27.09, grid_export_kwh=0.14, consumption_kwh=28.18, autarky_percent=3.85))
        leap = json.loads(self.cli("-H year -D 2024-06-01 -j", "history").stdout)
        self.assertEqual(leap["end_date"], "31.12.2024")
        self.assertFalse(self.cli("-H day -j", "history-error", 1).stdout)
        self.assertFalse(self.cli("-H day -j", "boundary", 1).stdout)
        args = "-H day -D 2026-12-16 "
        unix = self.cli(args + "--raw", "boundary").stdout
        self.assertEqual(unix, self.cli(args + "--raw-unix", "boundary").stdout)
        self.assertIn("2026-12-16 00:00,", self.cli(args + "--raw-local", "history").stdout)

    def test_console_json(self):
        self.assertEqual(json.loads(self.cli("-r EMS_POWER_PV -j").stdout),
                         dict(name="EMS_POWER_PV", value=420, unit="W", tag=0x01800001))
        self.assertEqual(json.loads(self.cli("-r EMS_BAT_SOC -j").stdout),
                         dict(tag=0x01800008, description="Batterie-Ladezustand in Prozent", type="uchar8", value=37))
        self.assertEqual(json.loads(self.cli("-r BAT_REQ_ASOC -b 1 -j", "battery").stdout), 95)
        self.assertEqual(self.cli("-r PVI_ON_GRID -b 0 -q").stdout, "true\n")
        self.assertEqual(json.loads(self.cli("--info -j").stdout)["sw_release"], 'v1"test\\line\n')
        module = json.loads(self.cli("-m 0 -j", "index32").stdout)
        self.assertEqual(module["module"], 0)
        self.assertEqual(module["data"]["BAT_REQ_DCB_COUNT"], 2)
        self.assertEqual([x["index"] for x in module["data"]["dcbs"]], [0,1])
        self.assertFalse(self.cli("-m 0 -j", "wrong-index", 1).stdout)
        self.assertEqual(len(json.loads(self.cli("-m 0 -j", "zero").stdout)["data"]["dcbs"]), 0)

    def test_history(self):
        for period, date, limits in [
            ("year","2024-06-01","01.01.2024 - 31.12.2024"),
            ("month","2024-02-29","01.02.2024 - 29.02.2024"),
            ("day","2026-03-29","29.03.2026 - 29.03.2026"),
            ("week","2026-10-25","19.10.2026 - 25.10.2026"),
        ]:
            with self.subTest(period=period):
                self.assertIn(limits, self.cli(f"-H {period} -D {date}", "history").stdout)
        self.assertEqual(self.cli("-H day -D 2026-03-29", "history").stderr.count("SPAN 82800"), 1)
        self.assertIn("SPAN 90000", self.cli("-H day -D 2026-10-25", "history").stderr)
        self.assertIn("SPAN 31622400", self.cli("-H year -D 2024-06-01", "history").stderr)
        self.assertFalse(self.cli("-H day --raw", "history-error", 1).stdout)
        r = self.cli("-H day -D 2026-01-01 --raw", "history")
        self.assertEqual(r.stdout.splitlines(), [
            "timestamp,pv_wh,bat_in_wh,bat_out_wh,grid_in_wh,grid_out_wh,consumption_wh",
            "1767222000,120.0,0.0,0.0,0.0,0.0,0.0"])


if __name__ == "__main__":
    unittest.main()
