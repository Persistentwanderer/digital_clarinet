"""Offline Playwright smoke test for the standalone WebSerial dashboard."""
import json
from pathlib import Path

from playwright.sync_api import sync_playwright


def main():
    errors = []
    with sync_playwright() as pw:
        browser = pw.chromium.launch()
        page = browser.new_page(offline=True)
        page.on("pageerror", lambda exc: errors.append(str(exc)))
        page.on("console", lambda msg: errors.append(msg.text) if msg.type == "error" else None)
        page.goto(Path(__file__).with_name("index.html").resolve().as_uri())
        assert "PASS" in page.locator("#selfTestBadge").inner_text()
        bars = page.locator(".ch-fill")
        assert bars.count() == 26
        first = bars.first.evaluate("el => el.style.width")
        page.wait_for_function("v => document.querySelector('.ch-fill').style.width !== v", arg=first)
        page.locator("#btnCalRest").click()
        page.locator("#btnCalPressed").click()

        def export():
            with page.expect_download() as download:
                page.locator("#btnExportJson").click()
            return json.loads(download.value.path().read_text())

        profile = export()
        assert len(profile["channels"]) == 26
        profile["debounce_ms"] = 73
        page.locator("#fileImportJson").set_input_files({
            "name": "roundtrip.json", "mimeType": "application/json",
            "buffer": json.dumps(profile).encode(),
        })
        page.wait_for_function("document.querySelector('#debNum').value === '73'")
        assert export() == profile
        page.locator("#btnMock").click()
        assert "OFF" in page.locator("#btnMock").inner_text()
        browser.close()
    assert not errors, errors
    print("Chromium offline: 26 bars, animation, calibration, JSON round-trip, mock toggle, no errors")


if __name__ == "__main__":
    main()
