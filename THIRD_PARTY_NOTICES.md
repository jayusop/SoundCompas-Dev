# Third-party notices

SoundCompas is licensed under the GNU Affero General Public License v3.0 or later (see `LICENSE`).
It is built with the following third-party software:

| Component | Use | Licence |
|---|---|---|
| JUCE 8 (juce-framework/JUCE) | plug-in wrappers, GUI, audio I/O | AGPLv3 (used under the AGPLv3 option) |
| Steinberg VST3 SDK (bundled with JUCE) | VST3 format | GPLv3 option (dual licensed) |
| Apple Audio Unit SDK (bundled with JUCE) | AU format, macOS | Apache License 2.0 |

| GeneralUser GS 2.0.3 (S. Christian Collins, schristiancollins.com) | default SoundFont bank, `Resources/SoundFonts/` | GeneralUser GS License v2.0 (free use, modification and redistribution; see `Resources/SoundFonts/GeneralUser-GS-LICENSE.txt`) |

Optional, not included: Salamander Grand Piano V3 (Alexander Holm; SF2 edition by FreePats), CC-BY 3.0. When you
place it in the overlay folder, credit "Salamander Grand Piano by Alexander Holm (CC-BY 3.0)" with work you
distribute that uses it.

GeneralUser GS is the only third-party sound data included. The fallback GM bank is synthesised by original
code at start-up. Other SoundFont banks that you load are covered by their own licences.

## Trademarks

Roland, Sound Canvas, SC-8850, SC-88, SC-55 and GS are trademarks of Roland Corporation. General MIDI and
GM2 are specifications of the MIDI Association / AMEI. VST is a registered trademark of Steinberg Media
Technologies GmbH. Audio Units is a trademark of Apple Inc. SoundFont is a registered trademark of Creative
Technology Ltd. Windows is a trademark of Microsoft Corporation.

These names are used only to describe compatibility (the MIDI implementation that SoundCompas follows). The
product, its icon and its front panel do not use any of these companies' logos, and SoundCompas is not
affiliated with or endorsed by them. No Roland firmware, ROM or sample data is used or included.
