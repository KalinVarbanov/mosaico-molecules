# IDEA Center release package

`mosaico-ideas.json` (project root) describes the release ZIP for the
mosaico.ai IDEA Center: website text and images, the `.irisfw` bundle, and the
device presentation (name, description, font and 64×64 icon in English and
Simplified Chinese) shown in Vibe Mode "Download Ideas" and "My Ideas".

The web upload form has no icon field, so the device icon only reaches the
board through this ZIP.

## Fonts

| Locale | Font | License |
| --- | --- | --- |
| en | `components/app_molecules/ui/fonts/DejaVuSans.ttf` | Bitstream Vera / DejaVu (`ui/fonts/LICENSE`) |
| zh-CN | `tools/ideas/fonts/SourceHanSansSC-Normal.otf` (not in git, 16 MB) | SIL OFL 1.1 (`fonts/OFL-SourceHanSansSC.txt`) |

Get the Chinese font from [adobe-fonts/source-han-sans](https://github.com/adobe-fonts/source-han-sans)
(rename it or edit the path). The packager only embeds the glyphs the text uses.

## Build the ZIP

From `esp-mosaico-vibe`, after the release bundle is in `release/`:

```powershell
python mosaico.py project package --project projects/molecules --output projects/molecules/build/ideas/molecules-<version>-ideas.zip
python mosaico.py project validate projects/molecules/build/ideas/molecules-<version>-ideas.zip --json
```

First upload (needs `python mosaico.py account login` first):

```powershell
python mosaico.py project upload projects/molecules/build/ideas/molecules-<version>-ideas.zip --create --yes --json
```

## Status

- 1.0.0: uploaded with `--create` on 2026-12-15 as draft `public_id`
  **SLHpmSTRe8ek** (package SHA-256 `77c4ecb8…f209`). Fixes before submission:
  rebuild the ZIP and upload with `--update SLHpmSTRe8ek`. Add the GitHub link in
  the web Edit form (the server ignores `external_links`), then submit.
