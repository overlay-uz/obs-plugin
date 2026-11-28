# Releasing the plugin

This repository is a mirror: the plugin is developed in the main overlay.uz project, and each release lands here as
one commit with its tag. The steps below are for the maintainers.

## First, a build without a tag

The Windows job has never run here yet, so every release starts the same way until it has passed once: after step 4,
push only the branch (`git push origin main`), run **Actions → Build → Run workflow** on `main` (this works while the
repository is still private) and install its artifact in OBS. It builds the plugin, the zip and the installer and keeps
them for 14 days; no release is made. Push the tag (step 5) only after that build works.

## Before the tag

1. In the main project, raise `version` in `buildspec.json` and add the section `## <version>` to `RELEASE.md`. The
   section becomes the release notes, so it is written for streamers.
2. Merge it there. Once per working copy of this repository, set its author: `git config user.name overlay.uz` and
   `git config user.email support@overlay.uz`.

## Publish

3. A release is cut from overlay.uz's main repository into this working copy as one commit, `Release X.Y.Z (overlay.uz
   <hash>)`, and the tag `vX.Y.Z`; nothing is pushed by it. Never edit this repository by hand.
4. Look through the new commit here: `git show --stat HEAD`.

## Push and tag

5. Push the branch and the tag together: `git push origin main vX.Y.Z`.
6. The tag starts `.github/workflows/build.yml`. Its `windows` job checks that the tag equals `version` in
   `buildspec.json` and that `RELEASE.md` has the section, builds the plugin, packs the zip, builds the installer and
   creates a **draft** release with these files:
   - `overlay-uz-windows-x64-installer.exe`: the installer, under a name without the version, so the link
     `releases/latest/download/overlay-uz-windows-x64-installer.exe` always gives the newest one;
   - `overlay-uz-X.Y.Z-windows-x64.zip`: the same plugin for a manual install;
   - `SHA256SUMS.txt`: the SHA-256 of both;
   - `LICENSE.txt` and the third-party notices (`THIRD-PARTY…` at the repository root); the job stops if there are
     none.

   The notes are the section of `RELEASE.md` plus a fixed footer: SmartScreen, the checksums and the tag of the source.

## Check the draft

7. Download the installer from the draft and check its checksum against `SHA256SUMS.txt`
   (`Get-FileHash -Algorithm SHA256 <file>` on Windows).
8. Close OBS, run the installer (SmartScreen: **More info → Run anyway**), open OBS, link it to an account and check
   the docks.

## Publish the release

9. Publish the draft by hand on GitHub. Only then do the links on overlay.uz lead to it: `releases/latest` skips
   drafts.
10. If this is the first public release, the main project turns its download button on afterwards.

A broken release is never edited in place: raise the version and release again.
