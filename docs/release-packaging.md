# Publishing DeepDeck firmware for Ahuyama

## Decision

Keep the [firmware release feed](https://github.com/DeepSea-Developments/DeepDeck.Ahuyama.fw/releases), semantic version tags and release notes. Change the application delivery format. Publish a versioned ZIP, a JSON manifest and a checksum list. Keep every existing release intact. The new format deliberately prevents the classic installer from treating a bare application as a complete flash image.

A shared feed can preserve **discovery** across versions. It cannot guarantee that old desktop clients handle a new package gracefully. If unmodified legacy clients must remain completely unaffected, leave their feed untouched, use a separate release feed for 0.7.0 and later and update Manager to combine both. This alternative would require a separate repository and a Manager change. The current implementation uses the original feed only.

## Why copying v0.6.1 is risky

| Consumer | What it reads | Consequence |
| --- | --- | --- |
| [Installer v0.5.0](https://github.com/DeepSea-Developments/DeepDeck.programmer/blob/v0.5.0/app.py) and the original main checkout | Selects the first asset ending in `.bin` and writes at zero. The erase option runs before the download. | Renaming a raw application does not fix the offset. Do not rely on asset order, release prose or a prerelease flag. Missing BIN metadata can cause an error in this client. Avoid its erase controls. |
| [Installer v0.6.0](https://github.com/DeepSea-Developments/DeepDeck.programmer/blob/v0.6.0/app.py) | Uses the literal `programmer.csv` with columns `file,memory`, downloads BIN assets and writes the listed files at their specified addresses. | No CSV disables its program buttons. Its display code also reads the first recognized asset without checking for an empty list. A ZIP-only release can cause a display error. Do not add a dummy CSV to suppress it. |
| [Firmware v0.6.1](https://github.com/DeepSea-Developments/DeepDeck.Ahuyama.fw/releases/tag/v0.6.1) | Four raw images and a CSV. The CSV maps bootloader, partition table, application and web filesystem to 0x1000, 0x8000, 0x20000 and 0x220000 respectively. | The first BIN in the observed API response was the bootloader. DeepDeck 0.7.0 embeds the editor. Replaying this layout can replace the wrong partition or erase settings. |
| Manager preview | Requests up to 100 published releases. Reads the tag, title, UTC publication date and prerelease flag. Uses size and download count from the matching ZIP, otherwise the classic DeepDeck.bin. | Only verified local applications are eligible for USB. GitHub metadata, hashes inside a downloaded package and release notes do not authorize flash operations. |

The Manager preview accepts RC2 and 0.7.0 for the v4 Wi-Fi editor. Its included USB target remains an older RC2 build. Do not present the existing Manager installer as a DeepDeck 0.7.0 updater. Do not ship its original RC2 ZIP as 0.7.0.

## Preparing a GitHub draft

1. Use the exact reviewed firmware commit. Set the GitHub tag to `v0.7.0`, the title to **DeepDeck 0.7.0 — Ahuyama** and the description to [the release text](v0.7.0.md). The release text is also packaged as README.md. If it changes, regenerate the package and both checksum lists. Keep this as a draft during hardware qualification.
2. Build the editor and the normal ESP32 application from the same version.txt. Run the editor tests, host tests and `python tests/package.py build/DeepDeck.bin build/release` against the normal image. Use a clean output directory. Never include test or fixture images.
3. Attach exactly **DeepDeck-0.7.0.zip**, **manifest.json** and **SHA256SUMS** from that directory. Leave GitHub's generated source archives alone. No loose BINs, programmer.csv, bootloader, partition table, web partition, device backup or personal profiles.
4. Verify the ZIP and manifest against SHA256SUMS, then verify the extracted files with the inner SHA256SUMS. Confirm the application descriptor, source version and editor agree. Check the actual files downloaded from the draft before publication. Keep a separate record of the trusted application digest.
5. Before advertising a supported upgrade, qualify a spare device for each claimed starting version, storage layout and active slot. Check normal boot, profile retention, Bluetooth input, browser approval, a recoverable interrupted update and restoration of the previous application and data. Record the exact tested hashes. Do not infer compatibility from flash capacity alone.
6. Update the release text with verified starting versions and instructions. If none have passed, keep the public stable release on hold. Do not publish a second copy under a different name just to reach old installers.

## Manager handoff

The catalog works without parsing the Markdown body. For tag `vX.Y.Z`, look up the exact asset `DeepDeck-X.Y.Z.zip` and keep the archive size distinct from the uncompressed application size. For older tags, read `DeepDeck.bin` by name. Treat a missing or ambiguous package as unavailable. Preserve GitHub's prerelease flag.

The outer schema 1 manifest lists the project, chip, version, application-only type, file name, byte counts and SHA-256 values for the ZIP, application and embedded editor. The inner manifest omits archive fields. Neither specifies a write address. An updater must derive the permissible target from the actual board, validated layout and active slot.

A subsequent Manager release can add a verified 0.7.0 target after qualification. Pin the reviewed application hash independently, validate the bounded archive and ESP32 descriptor, and keep the existing source, board, backup, readback and boot checks. Verify both upgrade and downgrade behavior. A compatible tag in the picker is never sufficient by itself.
