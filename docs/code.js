// Made from src/filters.c by tools/make_code_lines.py. Do not edit.
const FILTER_CODE = {
  "invert": {
    "line": 38,
    "code": [
      "uint8_t table[256];",
      "for (int v = 0; v < 256; v++) table[v] = (uint8_t)(255 - v);",
      "apply_table(img, table);"
    ]
  },
  "greyscale": {
    "line": 67,
    "code": [
      "int grey_of(const uint8_t *p)",
      "{",
      "    int sum = 299 * p[0] + 587 * p[1] + 114 * p[2];",
      "    return (sum + 500) / 1000;",
      "}"
    ]
  },
  "brightness": {
    "line": 46,
    "code": [
      "uint8_t table[256];",
      "for (int v = 0; v < 256; v++) table[v] = clamp_byte(v + amount);",
      "apply_table(img, table);"
    ]
  },
  "contrast": {
    "line": 57,
    "code": [
      "for (int v = 0; v < 256; v++) {",
      "    int distance = divide_rounded((v - 128) * percent, 100);",
      "    table[v] = clamp_byte(128 + distance);",
      "}"
    ]
  },
  "blur": {
    "line": 151,
    "code": [
      "const uint32_t *t = total + (size_t)x * 4;",
      "if (t[3] == 0) continue;       /* all invisible */",
      "for (int c = 0; c < 3; c++)",
      "    p[c] = (uint8_t)((t[c] + t[3] / 2) / t[3]);"
    ]
  },
  "sharpen": {
    "line": 234,
    "code": [
      "int difference = 4 * m[c]",
      "               - value_of(around[1], m, c, channels)",
      "               - value_of(around[3], m, c, channels)",
      "               - value_of(around[5], m, c, channels)",
      "               - value_of(around[7], m, c, channels);",
      "int change = divide_rounded(difference * percent, 100);",
      "out[c] = clamp_byte(m[c] + change);"
    ]
  },
  "edges": {
    "line": 259,
    "code": [
      "int gx = (v[2] + 2 * v[5] + v[8]) - (v[0] + 2 * v[3] + v[6]);",
      "int gy = (v[6] + 2 * v[7] + v[8]) - (v[0] + 2 * v[1] + v[2]);",
      "int strength = (int)(sqrt((double)(gx * gx + gy * gy)) + 0.5);",
      "out[0] = out[1] = out[2] = clamp_byte(strength);"
    ]
  }
};
