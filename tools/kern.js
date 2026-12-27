// Pair spacing for tools/font.js and tools/fontaa.js: px to add to the left letter's advance (or take off) for each letter pair.
// glyphs = [{ adv (px), rows: [{ y, l, r }], lsb, rsb }] for ASCII 32..126. rows: per inked row its first and last inked column,
// measured from the pen. lsb / rsb (optional): the outline's own margins left and right, in fractions of a px.
//  - with margins: letters drawn on whole pixels sit up to a pixel off their outline, so the gap of each pair is put back to
//    what the outlines want, rounded ("ol" and "ll" in Reroll look equally wide)
//  - always: at least one clear pixel between two letters, on the same row and on the row above / below (corners)
// Digit pairs are left alone, so numbers keep their width (timers don't twitch).
// Returns 95 strings of 95 chars; char - '0' = the px ('/' = -1, '.' = -2).
module.exports = function kernTable(glyphs) {
  const digit = i => i >= 16 && i <= 25;
  const right = g => Math.max(...g.rows.map(r => r.r)), left = g => Math.min(...g.rows.map(r => r.l));
  return glyphs.map((a, ai) => glyphs.map((b, bi) => {
    if (digit(ai) && digit(bi) || !a.rows.length || !b.rows.length) return '0';
    let gap = 99;
    for (const p of a.rows) for (const q of b.rows) if (Math.abs(p.y - q.y) <= 1) gap = Math.min(gap, a.adv + q.l - p.r - 1);
    let k = a.rsb === undefined ? 0 : Math.round(a.rsb + b.lsb) + right(a) + 1 - left(b) - a.adv;
    if (gap + k < 1) k = 1 - gap;
    return String.fromCharCode(48 + Math.max(-2, Math.min(9, k)));
  }).join(''));
};
