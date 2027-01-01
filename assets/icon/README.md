# Icon

Laetoli's icon: two footprints walking, for the 3.6-million-year-old prints the place is known for. It's the project's own
drawing, made for it, not taken or traced from the game, and the project's mark ([LEGAL.md](../../LEGAL.md)).

`laetoli.svg` is the source. `packaging/make_icons.sh` makes the rest from it: the PNG sizes, `laetoli.ico` for Windows and
`laetoli.icns` for macOS. They're committed, so a build needs no image tools. `scripts/check_tree.sh` admits images here only
under these names.
