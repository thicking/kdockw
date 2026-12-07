# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 KDockW contributors

"""First-run widget defaults that are deliberately suppressed by the common
test fixture."""

from __future__ import annotations

import pytest

from kdockw_e2e import config
from kdockw_e2e.waits import wait_until


@pytest.mark.kdockwrc({})
def test_first_run_adds_downloads_stack(kdockw) -> None:
    """A fresh profile still receives the Downloads Stack exactly once."""
    wait_until(
        lambda: "Downloads" in kdockw.item_names(),
        message="first-run Downloads Stack item",
    )
    settings = kdockw.read_config().get("DownloadsStack", {})
    assert config.as_bool(settings.get("DownloadsStackWidgetConfigured", "false"))
