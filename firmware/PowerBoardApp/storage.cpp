// PowerBoardApp - the FAT partition
#include "storage.h"
#include <FFat.h>

static bool mounted, tried;

bool storageBegin() {
  if (!tried) {
    tried = true;
    // Up to 4 open files: the web task writes while the ble task reads.
    mounted = FFat.begin(true, "/ffat", 4, "ffat");
  }
  return mounted;
}

bool storageOk() {
  return mounted;
}
