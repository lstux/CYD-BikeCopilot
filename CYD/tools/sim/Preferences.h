#pragma once
// Préférences factices pour le simulateur (rien n'est mémorisé)
#include <Arduino.h>
class Preferences {
 public:
  bool begin(const char *, bool = false) { return true; }
  void end() {}
  bool getBool(const char *, bool d = false) { return d; }
  int getInt(const char *, int d = 0) { return d; }
  double getDouble(const char *, double d = 0) { return d; }
  size_t putBool(const char *, bool) { return 1; }
  size_t putInt(const char *, int) { return 1; }
  size_t putDouble(const char *, double) { return 1; }
  bool isKey(const char *) { return false; }
  size_t getString(const char *, char *v, size_t n) {
    if (n) v[0] = 0;
    return 0;
  }
  size_t putString(const char *, const char *) { return 1; }
};
