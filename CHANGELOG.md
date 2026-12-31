# Changelog

## [1.4.3](https://github.com/flowtoys-inc/FlowtoysUpdater/compare/v1.4.2...v1.4.3) (2026-12-31)


### Bug Fixes

* end a flash even if a prop's last event is dropped ([#90](https://github.com/flowtoys-inc/FlowtoysUpdater/issues/90)) ([1c5cc2d](https://github.com/flowtoys-inc/FlowtoysUpdater/commit/1c5cc2d76c33e8b122b78414c895d56985eca82c))

## [1.4.2](https://github.com/flowtoys-inc/FlowtoysUpdater/compare/v1.4.1...v1.4.2) (2026-12-31)


### Bug Fixes

* keep the firmware menu open while downloads run ([#88](https://github.com/flowtoys-inc/FlowtoysUpdater/issues/88)) ([b97868d](https://github.com/flowtoys-inc/FlowtoysUpdater/commit/b97868d5472b566d6211b005beac2635d08d858e))
* preselect the latest firmware of the Vision's own type ([#87](https://github.com/flowtoys-inc/FlowtoysUpdater/issues/87)) ([3068071](https://github.com/flowtoys-inc/FlowtoysUpdater/commit/3068071b5fc250ad52d7c9443a28f1d31d2411bb))
* show Complete only when every prop is done ([#89](https://github.com/flowtoys-inc/FlowtoysUpdater/issues/89)) ([152b0b0](https://github.com/flowtoys-inc/FlowtoysUpdater/commit/152b0b08edada5ae791f7537f39c9e1be7aae3fa))

## [1.4.1](https://github.com/flowtoys-inc/FlowtoysUpdater/compare/v1.4.0...v1.4.1) (2026-12-27)


### Features

* list and download firmware from the command line ([a52c273](https://github.com/flowtoys-inc/FlowtoysUpdater/commit/a52c27386f60982e3d7939736a64d3ce9adf7e6a))
* local macOS release command for when no Mac runner is free ([#75](https://github.com/flowtoys-inc/FlowtoysUpdater/issues/75)) ([dd0613c](https://github.com/flowtoys-inc/FlowtoysUpdater/commit/dd0613c42f7c388743a9c2bcba1687de5135882a))
* show the mixed hardware revision warning in red ([#77](https://github.com/flowtoys-inc/FlowtoysUpdater/issues/77)) ([a41a366](https://github.com/flowtoys-inc/FlowtoysUpdater/commit/a41a3665b5ec0f4b565e6a1c7f0d55931fb9c9ce))


### Bug Fixes

* download firmware and app updates on Linux again ([a52c273](https://github.com/flowtoys-inc/FlowtoysUpdater/commit/a52c27386f60982e3d7939736a64d3ce9adf7e6a))
* no more crash when quitting during the first firmware download ([a52c273](https://github.com/flowtoys-inc/FlowtoysUpdater/commit/a52c27386f60982e3d7939736a64d3ce9adf7e6a))
* refuse Capsules that need different firmware together, allow C with D ([#78](https://github.com/flowtoys-inc/FlowtoysUpdater/issues/78)) ([1b070f9](https://github.com/flowtoys-inc/FlowtoysUpdater/commit/1b070f9c5e6a7af3e6e1fbe730eddd3ce6465f77))


### Documentation

* trim the protocol notes and move internal pages ([#80](https://github.com/flowtoys-inc/FlowtoysUpdater/issues/80)) ([ec5b829](https://github.com/flowtoys-inc/FlowtoysUpdater/commit/ec5b829e1a48848ba7e7b4ededc1e0484daeb63e))

## [1.4.0](https://github.com/flowtoys-inc/FlowtoysUpdater/compare/v1.3.0...v1.4.0) (2026-12-16)


### Features

* new capsule and vision connect page text ([#74](https://github.com/flowtoys-inc/FlowtoysUpdater/issues/74)) ([0ffd651](https://github.com/flowtoys-inc/FlowtoysUpdater/commit/0ffd65195752508cd0731f4713b7c1f651287bf6))


### Documentation

* correct when a Capsule leaves its bootloader ([#73](https://github.com/flowtoys-inc/FlowtoysUpdater/issues/73)) ([afcee51](https://github.com/flowtoys-inc/FlowtoysUpdater/commit/afcee51dfb0204dcb40bf6f4ea11cd6397b3c62c))
* link the changelog and explain versions in the README ([#71](https://github.com/flowtoys-inc/FlowtoysUpdater/issues/71)) ([82f8663](https://github.com/flowtoys-inc/FlowtoysUpdater/commit/82f8663e6b6d56a5b8c354bb8b37b94953785b79))

## [1.3.0](https://github.com/flowtoys-inc/FlowtoysUpdater/compare/v1.2.1...v1.3.0) (2026-12-12)


### Features

* add a headless CLI mode (--list, --flash) and a CI launch smoke test ([#67](https://github.com/flowtoys-inc/FlowtoysUpdater/issues/67)) ([5764bc8](https://github.com/flowtoys-inc/FlowtoysUpdater/commit/5764bc8abab888e57aa5d9ae817f9e24dd27a142))
* **updater:** fetch self-updates over HTTPS and check their sha256 ([#64](https://github.com/flowtoys-inc/FlowtoysUpdater/issues/64)) ([1458617](https://github.com/flowtoys-inc/FlowtoysUpdater/commit/1458617e8e161a5dcbf08a2781dfeca2e6d85a27))


### Bug Fixes

* confirm Capsule flashes by reading back the app version ([#56](https://github.com/flowtoys-inc/FlowtoysUpdater/issues/56)) ([00c8ebf](https://github.com/flowtoys-inc/FlowtoysUpdater/commit/00c8ebf55f607dbfad2848ffbcc713bfda02e034))
* download firmware over HTTPS from updater.flowtoys.com ([#58](https://github.com/flowtoys-inc/FlowtoysUpdater/issues/58)) ([cb80fb8](https://github.com/flowtoys-inc/FlowtoysUpdater/commit/cb80fb862e45a3503ae16f742eae20639119c8ae))
* drain late status replies and stop waiting forever for ProgramDone ([#70](https://github.com/flowtoys-inc/FlowtoysUpdater/issues/70)) ([5145f47](https://github.com/flowtoys-inc/FlowtoysUpdater/commit/5145f4770ff87221aa821711893627ff1bb52fd3))
* never delete a local .fwimg the user picked ([#66](https://github.com/flowtoys-inc/FlowtoysUpdater/issues/66)) ([85b2be3](https://github.com/flowtoys-inc/FlowtoysUpdater/commit/85b2be3a376ec8510d357acc5ba547abb06d1ff5))
* never send a Data packet built from a stale ack after a missed status reply ([#69](https://github.com/flowtoys-inc/FlowtoysUpdater/issues/69)) ([61929e1](https://github.com/flowtoys-inc/FlowtoysUpdater/commit/61929e1d1c87195964fac766b42912953ff5caa5))


### Documentation

* publish desktop releases to S3, not cPanel ([#60](https://github.com/flowtoys-inc/FlowtoysUpdater/issues/60)) ([de5c339](https://github.com/flowtoys-inc/FlowtoysUpdater/commit/de5c33926da20a4b11a255e893d2197002f8c596))
* title Claude sessions by task state ([#59](https://github.com/flowtoys-inc/FlowtoysUpdater/issues/59)) ([aeac899](https://github.com/flowtoys-inc/FlowtoysUpdater/commit/aeac899dc9cfa6c273053ae7d07bd47cb520c54d))

## [1.2.1](https://github.com/flowtoys-inc/FlowtoysUpdater/compare/1.2.0...v1.2.1) (2026-11-17)


### Bug Fixes

* name DownloadTask parameter used in Debug log ([#51](https://github.com/flowtoys-inc/FlowtoysUpdater/issues/51)) ([348d513](https://github.com/flowtoys-inc/FlowtoysUpdater/commit/348d5137aac93fba2754d0c86ef8fb92314bc53f))
* port hardware-mismatch prompt to async message box for JUCE bump ([#50](https://github.com/flowtoys-inc/FlowtoysUpdater/issues/50)) ([c3ac725](https://github.com/flowtoys-inc/FlowtoysUpdater/commit/c3ac7257799bd6956c5a9843b9c080741f97271e))


### Documentation

* bring brain/ in line with current code and CI ([#47](https://github.com/flowtoys-inc/FlowtoysUpdater/issues/47)) ([17295b9](https://github.com/flowtoys-inc/FlowtoysUpdater/commit/17295b9ef0b35464592e4600d1eb04b7b9c2a724))
* document where users download the updater and which help articles to update ([#43](https://github.com/flowtoys-inc/FlowtoysUpdater/issues/43)) ([ffb8d21](https://github.com/flowtoys-inc/FlowtoysUpdater/commit/ffb8d2155aa174f2024a2a4659013b941c53d8d7))
* move docs/ to brain/ and add the routing table ([#45](https://github.com/flowtoys-inc/FlowtoysUpdater/issues/45)) ([61066c0](https://github.com/flowtoys-inc/FlowtoysUpdater/commit/61066c08c37b7c45f07f5a6dd94a70e0795e8dad))
