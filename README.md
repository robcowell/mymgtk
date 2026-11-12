# mymgtk

A modern Linux editor for maxYMiser music (Atari ST YM2149 and STe DMA), aiming at feature parity with gwEm's
maxYMiser FM v1.67 and loading and saving its files exactly. Work in progress: see `docs/plan.md`.

It keeps maxYMiser's screen layout: the panels and buttons at the top left, the instruments down the right,
the channels below. So far: the pattern editor (three YM tracks, and the STe DMA track when it's on;
FastTracker 2 keys), the song editor with its preset patterns, the instrument banks and editor (de-tune matrix,
sequences, parameters, digidrums), the sequence editor, transpose, remap, expand/shrink, zap, undo; loading and
saving maxYMiser's SNDH, .MYS, .MYV and .MYI files exactly as maxYMiser does (ICE-packed files load).

gwEm's replayer (public domain) is in `third_party/`; saved SNDH files carry it, assembled from that source.

maxYMiser is © gwEm (Gareth Morris); this is an independent editor for its files. Music made with maxYMiser's
sound should credit maxYMiser, as its licence asks.
