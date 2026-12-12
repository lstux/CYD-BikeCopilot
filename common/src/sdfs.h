// Système de fichiers de la carte SD, commun à toutes les cartes.
// Par défaut : bibliothèque SD (bus SPI : CYD, T4). Avec -DSDFS_MMC=1 : SD_MMC (bus SDMMC : ONX2432G028).
// Le code commun écrit SDFS.open(...), SDFS.exists(...) ; File est le même type dans les deux cas.
#pragma once
#if defined(SDFS_MMC) && SDFS_MMC
#include <SD_MMC.h>
#define SDFS SD_MMC
#else
#include <SD.h>
#define SDFS SD
#endif
