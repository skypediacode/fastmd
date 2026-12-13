#pragma once

#include <QChar>
#include <QStringView>

#include <bit>

// SSE2 is part of the x64 baseline, so it needs no runtime detection. Other
// targets use the scalar version, which is also kept for differential tests.
#if defined(_M_X64) || defined(__x86_64__)
#define FASTMD_SSE2 1
#include <emmintrin.h>
#endif

namespace TextScan {

inline qsizetype countWordsScalar(const char16_t* p, qsizetype n, bool inWord = false)
{
    qsizetype words = 0;
    for (qsizetype i = 0; i < n; ++i) {
        const bool space = QChar(p[i]).isSpace();
        words += !space && !inWord;
        inWord = !space;
    }
    return words;
}

#ifdef FASTMD_SSE2

namespace detail {

// 0xFFFF in every lane holding a code unit that QChar::isSpace() accepts.
inline __m128i spaceLanes(__m128i v)
{
    const auto equals = [v](int c) { return _mm_cmpeq_epi16(v, _mm_set1_epi16(short(c))); };
    // Unsigned "lo <= v < lo + count": saturating subtraction leaves zero.
    const auto within = [v](int lo, int count) {
        const __m128i offset = _mm_sub_epi16(v, _mm_set1_epi16(short(lo)));
        return _mm_cmpeq_epi16(_mm_subs_epu16(offset, _mm_set1_epi16(short(count - 1))),
                               _mm_setzero_si128());
    };
    __m128i space = _mm_or_si128(equals(0x20), within(0x09, 5));
    // Most blocks are ASCII; only then are the Unicode spaces worth testing.
    if (_mm_movemask_epi8(_mm_cmpeq_epi16(_mm_subs_epu16(v, _mm_set1_epi16(0x7F)),
                                          _mm_setzero_si128())) != 0xFFFF) {
        space = _mm_or_si128(space, _mm_or_si128(equals(0x85), equals(0xA0)));
        space = _mm_or_si128(space, _mm_or_si128(equals(0x1680), within(0x2000, 11)));
        space = _mm_or_si128(space, _mm_or_si128(within(0x2028, 2), equals(0x202F)));
        space = _mm_or_si128(space, _mm_or_si128(equals(0x205F), equals(0x3000)));
    }
    return space;
}

} // namespace detail

inline qsizetype countWords(const char16_t* p, qsizetype n)
{
    qsizetype words = 0;
    qsizetype i = 0;
    unsigned inWord = 0;
    for (; n - i >= 16; i += 16) {
        const __m128i lo = _mm_loadu_si128(reinterpret_cast<const __m128i*>(p + i));
        const __m128i hi = _mm_loadu_si128(reinterpret_cast<const __m128i*>(p + i + 8));
        const unsigned spaces = unsigned(_mm_movemask_epi8(
            _mm_packs_epi16(detail::spaceLanes(lo), detail::spaceLanes(hi))));
        const unsigned word = ~spaces & 0xFFFFu;
        // A word starts where a word unit does not follow another one.
        words += std::popcount(word & ~((word << 1) | inWord));
        inWord = word >> 15;
    }
    return words + countWordsScalar(p + i, n - i, inWord != 0);
}

#else

inline qsizetype countWords(const char16_t* p, qsizetype n)
{
    return countWordsScalar(p, n);
}

#endif

// QStringView::indexOf(needle, from, Qt::CaseInsensitive) for a needle that
// starts with a caseless character such as '<'. Qt folds every code unit it
// passes; this jumps between occurrences of the first one.
inline qsizetype indexOfTag(QStringView text, QStringView needle, qsizetype from = 0)
{
    for (qsizetype i = text.indexOf(needle.front(), from); i >= 0;
         i = text.indexOf(needle.front(), i + 1)) {
        if (text.sliced(i).startsWith(needle, Qt::CaseInsensitive))
            return i;
    }
    return -1;
}

} // namespace TextScan
