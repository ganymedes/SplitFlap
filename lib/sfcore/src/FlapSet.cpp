#include "FlapSet.h"

namespace sf {

namespace {

constexpr char32_t kReplacement = 0xFFFD;

// UTF-8 for Ä Ö Ü
const char* const kUmlautLabels[3] = {"\xC3\x84", "\xC3\x96", "\xC3\x9C"};
const char* const kSymbolLabels[3] = {"$", "&", "#"};

const char* const kLabels[kFlapCount] = {
    " ", "A", "B", "C", "D", "E", "F", "G", "H", "I", "J", "K", "L", "M", "N",
    "O", "P", "Q", "R", "S", "T", "U", "V", "W", "X", "Y", "Z", nullptr, nullptr,
    nullptr, "0", "1", "2", "3", "4", "5", "6", "7", "8", "9", ":", ".", "-", "?", "!",
};

// Base letter of each Latin-1 capital U+00C0 to U+00DE. '_' marks the
// characters handled separately in expand(); U+00D7 (×) has no flap.
const char kLatin1Base[] = {
    'A', 'A', 'A', 'A', '_', 'A', '_', 'C', 'E', 'E', 'E', 'E', 'I', 'I', 'I', 'I',  // C0-CF
    'D', 'N', 'O', 'O', 'O', 'O', '_', ' ', 'O', 'U', 'U', 'U', '_', 'Y', '_',       // D0-DE
};

bool isContinuation(unsigned char b) { return (b & 0xC0) == 0x80; }

// Writes the characters cp turns into (at most 3) to out and returns how many.
// The result only holds characters that flapFor() understands, or others
// that end up blank.
size_t expand(char32_t cp, FlapSetVariant variant, char32_t* out) {
  if (cp < 0x80) {
    if (cp == '\r') return 0;
    if (cp >= 'a' && cp <= 'z') cp -= 'a' - 'A';
    if (cp == '\t') cp = ' ';
    out[0] = cp;
    return 1;
  }

  if (cp >= 0xE0 && cp <= 0xFE && cp != 0xF7) cp -= 0x20;  // Latin-1 lowercase

  switch (cp) {
    case 0xC4:  // Ä
    case 0xD6:  // Ö
    case 0xDC:  // Ü
      if (variant == FlapSetVariant::Umlauts) {
        out[0] = cp;
        return 1;
      }
      out[0] = cp == 0xC4 ? 'A' : cp == 0xD6 ? 'O' : 'U';
      out[1] = 'E';
      return 2;
    case 0xC6:  // Æ
      out[0] = 'A';
      out[1] = 'E';
      return 2;
    case 0x152:  // Œ
    case 0x153:  // œ
      out[0] = 'O';
      out[1] = 'E';
      return 2;
    case 0xDF:    // ß
    case 0x1E9E:  // ẞ
      out[0] = 'S';
      out[1] = 'S';
      return 2;
    case 0xDE:  // Þ
      out[0] = 'T';
      out[1] = 'H';
      return 2;
    case 0xFF:  // ÿ
      out[0] = 'Y';
      return 1;
    case 0xA0:  // no-break space
      out[0] = ' ';
      return 1;
    case 0x2010:  // hyphen
    case 0x2011:  // non-breaking hyphen
    case 0x2012:  // figure dash
    case 0x2013:  // en dash
    case 0x2014:  // em dash
    case 0x2212:  // minus sign
      out[0] = '-';
      return 1;
    case 0x2026:  // …
      out[0] = out[1] = out[2] = '.';
      return 3;
    default:
      break;
  }

  if (cp >= 0xC0 && cp <= 0xDE) {
    out[0] = static_cast<unsigned char>(kLatin1Base[cp - 0xC0]);
    return 1;
  }

  out[0] = ' ';
  return 1;
}

// Flap number of one character from expand(), or kBlankFlap if it has none.
uint8_t flapFor(char32_t c, FlapSetVariant variant) {
  if (c >= 'A' && c <= 'Z') return static_cast<uint8_t>(c - 'A' + 1);
  if (c >= '0' && c <= '9') return static_cast<uint8_t>(c - '0' + 30);
  switch (c) {
    case ':': return 40;
    case '.': return 41;
    case '-': return 42;
    case '?': return 43;
    case '!': return 44;
    default: break;
  }
  if (variant == FlapSetVariant::Umlauts) {
    switch (c) {
      case 0xC4: return 27;
      case 0xD6: return 28;
      case 0xDC: return 29;
      default: break;
    }
  } else {
    switch (c) {
      case '$': return 27;
      case '&': return 28;
      case '#': return 29;
      default: break;
    }
  }
  return kBlankFlap;
}

}  // namespace

const char* flapLabel(uint8_t flap, FlapSetVariant variant) {
  if (flap >= kFlapCount) return nullptr;
  if (flap >= 27 && flap <= 29) {
    return (variant == FlapSetVariant::Umlauts ? kUmlautLabels : kSymbolLabels)[flap - 27];
  }
  return kLabels[flap];
}

size_t decodeUtf8(const char* s, size_t len, char32_t& cp) {
  const unsigned char* b = reinterpret_cast<const unsigned char*>(s);
  cp = kReplacement;
  if (len == 0) return 0;

  if (b[0] < 0x80) {
    cp = b[0];
    return 1;
  }

  size_t need;
  char32_t value;
  unsigned char min2 = 0x80;  // allowed range of the second byte
  unsigned char max2 = 0xBF;
  if (b[0] >= 0xC2 && b[0] <= 0xDF) {
    need = 2;
    value = b[0] & 0x1F;
  } else if (b[0] >= 0xE0 && b[0] <= 0xEF) {
    need = 3;
    value = b[0] & 0x0F;
    if (b[0] == 0xE0) min2 = 0xA0;  // overlong
    if (b[0] == 0xED) max2 = 0x9F;  // UTF-16 surrogates
  } else if (b[0] >= 0xF0 && b[0] <= 0xF4) {
    need = 4;
    value = b[0] & 0x07;
    if (b[0] == 0xF0) min2 = 0x90;  // overlong
    if (b[0] == 0xF4) max2 = 0x8F;  // above U+10FFFF
  } else {
    return 1;
  }

  if (len < need || b[1] < min2 || b[1] > max2) return 1;
  for (size_t i = 1; i < need; i++) {
    if (!isContinuation(b[i])) return 1;
    value = (value << 6) | (b[i] & 0x3F);
  }
  cp = value;
  return need;
}

std::vector<uint8_t> textToFlaps(const char* utf8, size_t len, FlapSetVariant variant,
                                 size_t maxFlaps) {
  std::vector<uint8_t> flaps;
  flaps.reserve(len < maxFlaps ? len : maxFlaps);

  size_t pos = 0;
  while (pos < len && flaps.size() < maxFlaps) {
    char32_t cp;
    pos += decodeUtf8(utf8 + pos, len - pos, cp);

    if (cp == '|' || cp == '\n') {
      flaps.push_back(kLineBreak);
      continue;
    }

    char32_t chars[3];
    size_t n = expand(cp, variant, chars);
    for (size_t i = 0; i < n && flaps.size() < maxFlaps; i++) {
      flaps.push_back(flapFor(chars[i], variant));
    }
  }
  return flaps;
}

}  // namespace sf
