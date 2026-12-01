# 06: System icon cards: one table of years, and the small variant

Base: branch **`thor/icons-snesmini-style`** (not `thor/integ-pr3`): 79 system "cards" (384x384, Creato Display,
the libretro "Systematic" device pictures, CC BY 4.0) drawn by `tools/system-icons/make-icons.py`, and the themes
where a system's card is its whole tile (Peel, Peel Light, Thor OLED's shelf). Its last commit is a **WIP**: the small
variant's generator only. Previews of the current state were made with the repo's headless renders.

Style note: the cards follow the *style* of a third-party EmulationStation theme that has **no licence** — its
graphics must never be used, copied or traced. Everything is drawn by `make-icons.py` from BananaOS's own material.

## The owner's decisions (2026-12-01)

1. **Years: the cards' table wins, everywhere.** The Thor OLED theme's top screen prints its own system years (e.g.
   "Nintendo · 1985" next to a card saying 1983; Master System, PC Engine CD, Amiga differ too). Make every place that
   prints a system's year take it from the **same single table** the cards use; no second table. Where a card has no
   year (Arcade, ScummVM, EasyRPG, CHIP-8), print none there either.
2. **Small variant: yes.** Under ~60 px the card's text doesn't read. Wire the frame+picture, no-text small variant
   into every place a system icon is drawn under ~60 px: the Peel game list's system badges, the Thor OLED "last
   played" box, and any other small system icon you find (list them). Pick by drawn size, not by theme name.
3. Apps/collections/the PC games dock shortcut: **skip** (keep their current tiles).

## Done means

- One year table (where it lives and who reads it, documented); the Thor OLED top screen shows the cards' years.
- The small variant in all small places; render tests (`ui/` `make test` headless renders) that fail before and pass
  after for: a Thor OLED top screen year, a Peel game-list badge, the "last played" box.
- `make test` and `make theme-studio` green (the Theme Studio's templates and wasm copy embed the icons: rebuild
  them as the repo's tools do).
- Updated preview renders attached to the draft PR (against `thor/icons-snesmini-style`).
