# VERGOS updates

After installation, VERGOS updates itself from **its own** signed apt repository. It does not use the previous distribution's update server or keyring. Debian 13 and Debian security sources stay in place.

The existing VERGOS background updater is kept: Settings > Updates, the automatic update timer, and the usual notification when updates are ready or a restart is needed.

## The one place the repository URL lives

Edit only this file:

```
packages/vergos-base/files/apt/vergos-repo.url
```

It currently contains the placeholder:

```
https://packages.vergos.example/debian
```

The real host will be a Cloudflare R2 bucket with a custom domain. After you change that one line, rebuild `vergos-base` (or the ISO). The package build writes `/etc/apt/sources.list.d/vergos.sources` and the apt pin from that URL.

While the URL host is still under `.example`, `vergos-base` installs the URL file and the pin that blocks the previous distribution, and it does not install `vergos.sources`. An update check then uses Debian's sources only, so Settings does not report that VERGOS's update server could not be reached.

Settings, the Store, and the background updater read the host from the installed source file, so they follow the same URL once that source is installed.

## What the image installs

| Path | Role |
| --- | --- |
| `/etc/apt/sources.list.d/vergos.sources` | VERGOS packages, `Signed-By` the VERGOS keyring |
| `/usr/share/keyrings/vergos-archive-keyring.asc` | Public key only |
| `/etc/apt/preferences.d/vergos.pref` | VERGOS origin pinned at 1001; the previous distribution origin pinned to never install |
| Debian 13 / security sources | Unchanged |

`vergos.sources`, `vergos-apps.sources`, and `vergos-updates-keyring.asc` are not installed.

## Generate the signing key

Never commit the private key.

```sh
tools/generate-vergos-signing-key.sh "$HOME/.secrets/vergos-signing-key.asc"
```

That writes:

- the private key to the path you gave
- the public key to `packages/vergos-base/files/apt/vergos-archive-keyring.asc`

Commit only the public keyring. Put the private key in the GitHub Actions secret `VERGOS_SIGNING_KEY`.

The repository currently ships a bootstrap public key so the image has a keyring to install. Generate your own pair with the script above, replace `vergos-archive-keyring.asc`, and use that private key as `VERGOS_SIGNING_KEY` before the first real publish. The bootstrap private key is not in the repository.

If you replace the key later, generate a new pair, commit the new public keyring, update the secret, and publish a `vergos-base` update signed by the old key first so installed systems learn the new key.

## GitHub Actions

`.github/workflows/vergos-updates.yml` runs on pushes to `main` and by hand.

1. Builds changed packages with `./build-iso.sh --packages` (or every package if you tick **all_packages**).
2. Creates apt metadata with reprepro and signs it with `VERGOS_SIGNING_KEY`.
3. Uploads the repository to R2 with the S3 API.

ISO checksum signing still accepts `VERGOS_UPDATES_KEY`. The same private key can be passed as `VERGOS_SIGNING_KEY`; the build treats either name as the update key.

## Secrets and infrastructure you must create

GitHub Actions secrets:

- `VERGOS_SIGNING_KEY` — ASCII-armoured private key from the generate script
- `R2_ACCOUNT_ID` — Cloudflare account id
- `R2_ACCESS_KEY_ID` — R2 S3 access key
- `R2_SECRET_ACCESS_KEY` — R2 S3 secret
- `R2_BUCKET` — bucket name

Cloudflare:

- An R2 bucket
- Public read for the repository objects
- A custom domain on that bucket
- The custom domain written into `vergos-repo.url` (replacing `https://packages.vergos.example/debian`)

Until those exist, the placeholder URL stays in `vergos-repo.url` and installed systems do not enable the VERGOS apt source. They will not receive VERGOS package updates. Debian updates still work.

## Local publish

```sh
VERGOS_ALL=1 ./build-iso.sh --packages
VERGOS_SIGNING_KEY="$(cat "$HOME/.secrets/vergos-signing-key.asc")" \
  tools/publish-vergos-repo.sh out/debs /tmp/vergos-repo
```

Add the four `R2_*` variables to upload.
