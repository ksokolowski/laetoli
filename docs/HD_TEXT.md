# HD text

In Enhanced, text is drawn in a bundled face (Goldman, `assets/fonts/`, under the OFL) instead of the game's pixel letters. Classic never uses it. `LAETOLI_FONT` names another TTF file or folder to try.

| Where | Face | Colours |
|---|---|---|
| Menus, the hint, secret marks | Regular, Bold for headings | The game's menu palette |
| Status bar: labels and values | Bold | The bar's own, from the level's palette |
| Level summary: words and numbers | Bold, as the bar | Each glyph's own, read from the page |

A letter or digit is fitted to the box the game's own glyph fills, so the layout is the game's.

## The level summary's look

Seven looks were tried. **B is in use,** as it is the status bar's own recipe: the same face and edge. D was used first. Switching is one line: `kTallyLook` in `src/presentation/tally_text.hpp`, as `{bold, shade, thin_edge}`.

| Look | Weight | Shade | Edge | `kTallyLook` |
|---|---|---|---|---|
| A | Bold | yes | full | `{true, true, false}` |
| **B** | Bold | no | full | `{true, false, false}` |
| C | Bold | no | thin | `{true, false, true}` |
| D | Regular | yes | full | `{false, true, false}` |
| E | Regular | no | full | `{false, false, false}` |
| F | Regular | no | thin | `{false, false, true}` |
| G | Regular | yes | thin | `{false, true, true}` |

- **Weight:** Bold is the status bar's face; its `0` has a small middle. Regular's `0` is an open rounded box, nearer the game's.
- **Shade:** the glyph's darker colour, one game pixel right and down, behind the letter. The dark edge goes round the letter and the shade together, so it reads as a second, lighter outline. In the game the shade is inside the letter, on its lower right; drawing it there would be new code.
- **Against the status bar:** the bar's digits are Bold with a full edge, a lighter band across the top, and a soft shade that shows on its mid-tone background. On the summary's black a shade can't be darker than what's behind it, which is why it showed as an outline. B has no lighter band; its digits are flat gold.
- **Edge:** full is one game pixel of the glyph's darkest colour, as the game's letters have. Thin is a third of that.

A letter with a sprite over it, such as a falling bonus, stays the game's own pixel letter for that moment in every look.
