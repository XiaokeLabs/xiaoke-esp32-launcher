#pragma once

// A registration result is never an install manifest. A missing result
// indicates a failed lookup and must not be shown as "no update".
struct LauncherUpdateHint {
  bool checked = false;
  char version[32]{};
  char sha256[65]{};
};
