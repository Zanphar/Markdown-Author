# Markdown Author website

A self-contained static site for the Markdown Author product. It has no build step and
no external requests: screenshots, fonts, interactions and downloads are all local.

## Preview

From the repository root:

```sh
python -m http.server 4173 --directory site
```

Open <http://127.0.0.1:4173>.

## Refresh assets and downloads

After rebuilding the Windows release with `dist.bat`, run:

```powershell
.\site\refresh-downloads.ps1
```

The script copies the latest screenshots and application icon, copies the portable ZIP
and installer, creates a source archive from the current tree, and writes
`downloads/CHECKSUMS.txt`. The page has the current checksums in its download section.

## Structure

```text
site/
  index.html                 Product page
  styles.css                 Responsive dark/light visual system
  script.js                  Theme toggle, mobile menu, checksum copy
  assets/                    Screenshots and application icon
  downloads/                 Installer, portable ZIP, source ZIP, checksums
  refresh-downloads.ps1      Rebuilds assets and downloads from the repository
```

The site can be hosted on any static host. It makes no network requests and does not
collect analytics.
