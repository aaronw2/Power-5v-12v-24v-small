// PowerBoardApp - the FAT partition ("ffat"): expressions and the problem log
#pragma once

// Mounts it once (the first start formats it, about a second). True if
// it's there. Call it while only setup() runs.
bool storageBegin();
bool storageOk();
