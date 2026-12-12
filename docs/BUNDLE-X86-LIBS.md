# Bundling x86 Libraries

The script `x86-libs-bundle/box64-bundle-x86-libs.sh` is provided to download, extract, and re-bundle x86_64 and x86 libraries for use with Box64/Box32 and Box86. This bundle improves Box emulation by providing libraries that are not wrapped yet. In a perfect world, the application or game would already provide these libraries but that is not always the case. The bundle archive provides a much smaller size compared to using a full root file system of an operating system.

## Usage

### User

Add `--debug` to any command to log every command that is run, along with every file that `tar`, `cpio`, and `unzip` handle. Without it, `--build` is silent unless it fails.

Add `--variant <NAME>` to any command to use a different list of packages. It reads `x86-libs-bundle/box64-bundle-x86-libs-<NAME>.csv` and the archives are named with the same `-<NAME>` suffix. Available variants:

- `android` = Libraries for the Android (bionic) build of Box64. These are not compatible with the regular Linux (glibc) build.
- `ubuntu` = Libraries only from Ubuntu LTS releases. Each library is taken from the newest release that provides it, starting with Ubuntu 24.04 and falling back to Ubuntu 22.04, 20.04, 18.04, and then 16.04 so that the libraries stay compatible with older Linux distributions. Ubuntu 26.04 is only used for libraries that no older LTS release provides (for example, SDL3).

```
sudo ./x86-libs-bundle/box64-bundle-x86-libs.sh --install --variant android
```

Install the bundle from the latest [GitHub release](https://github.com/ptitSeb/box64/releases/latest). This only requires `coreutils`, `curl`, and `tar`.

```
sudo ./x86-libs-bundle/box64-bundle-x86-libs.sh --install
```

The bundle can also be installed as part of a Box64 installation by turning on the `BUNDLE_X86_LIBS` option. It is off by default. From the `build` directory of a [compiled Box64](COMPILE.md):

```
cmake .. -D BUNDLE_X86_LIBS=ON
make -j4
sudo make install
```

Optionally set the environment variable `DESTDIR` to extract to a different location than `/`.

```
DESTDIR=/tmp/box64 ./x86-libs-bundle/box64-bundle-x86-libs.sh --install
```

```
make install DESTDIR=/tmp/box64
```

The checksums of the latest release are compared to the local files first. If every file matches, nothing is downloaded. If at least one file is missing or different, the whole bundle is downloaded, extracted, and then verified.

### Administrator

Build the bundle from Linux distribution packages. Install the required dependencies for the bundle script.

- Arch Linux
    ```
    sudo pacman -S -y -u
    sudo pacman -S binutils coreutils curl rpm-tools tar zstd
    ```
- Debian
    ```
    sudo apt-get update
    sudo apt-get install binutils coreutils curl rpm2cpio tar zstd
    ```
- Fedora
    ```
    sudo dnf install binutils coreutils curl tar zstd
    ```

Run `x86-libs-bundle/box64-bundle-x86-libs.sh --build`. This will create two archives:
- `box64-bundle-x86-libs.tar.gz` = All of the extracted library files in the directory structure of `usr/lib/box64-i386-linux-gnu` and `usr/lib/box64-x86_64-linux-gnu`.
- `box64-bundle-x86-pkgs.tar.gz` = All of the Linux distribution packages used to extract the library files. This is only created for preservation purposes and is otherwise unused.

Extract the library archive manually. Box will automatically search these paths for library files to emulate.

```
sudo tar --extract --no-same-owner --file box64-bundle-x86-libs.tar.gz --directory /
```

### Developer

Add new packages to the `x86-libs-bundle/box64-bundle-x86-libs.csv` file in the format of `<PACKAGE_URL>,<SHA256_CHECKSUM>`.

Add packages for a variant to its own `x86-libs-bundle/box64-bundle-x86-libs-<NAME>.csv` file in the same format.

Supported packages:
- DEB (Debian)
- DEB (Termux) for Android libraries
- EOPKG (Solus)
- RPM (Fedora)
- XBPS (Void Linux)

Preference of operating system packages that provide a library:
1. RPMs from AlmaLinux 9 provide 10 years of updates.
2. DEBs from Debian 11 provide 5 years of updates.
3. EOPKG from Solus provide old variants of obscure 32-bit libraries.
4. XBPS from Void Linux provide updated variants of obscure 32-bit libraries.
5. Other (wherever a library is packaged)

Packages must be downloaded from URLs that never change, such as the AlmaLinux and CentOS vaults or the Debian archive, so that the bundle is reproducible. The `ubuntu` variant uses the [Ubuntu snapshot service](https://snapshot.ubuntu.com/) which keeps every package that was in the Ubuntu archive at the time in the URL (for example, `https://snapshot.ubuntu.com/ubuntu/20261125T000000Z/pool/`). Update the Ubuntu packages by changing URLs to a newer time stamp, updating the package versions, and updating the SHA256 checksums.

Some essential libraries will always be emulated and should be bundled. The full list can be found in the [in the core source code](https://github.com/ptitSeb/box64/blob/v0.4.0/src/core.c#L413).

Some essential library files will never be emulated (only natively wrapped instead) and should not be bundled. This includes glibc, OpenGL, Vulkan, and X11/Xorg libraries. The full list can be found [in the library source code](https://github.com/ptitSeb/box64/blob/v0.4.0/src/librarian/library.c#L440). Other libraries with lots of dependencies, such as GTK, require all dependencies to be installed for emulation to work. This becomes dependency hell and should be avoided.

For finding package names that contain a specific library file, use the [pkgs.org website](https://pkgs.org/). Otherwise, use one of these package manager commands on a x86_64 Linux distribution:
- DEB
    - `apt-file <LIBRARY_FILE>`
- EOPKG
    - Does not support file search. Use pkgs.org instead.
- RPM
    - `dnf provides "*/<LIBRARY_FILE>*"`
- XBPS
    - `xbps-query --repository --ownedby <LIBRARY_FILE>`

Once the package name is found, find the exact URL for downloading it.
- DEB = Explore "main" and "contrib". Search for packages with the name "deb11" in it. Use the "amd64.deb" and "i386.deb" packages.
    - https://archive.debian.org/debian/pool/
- EOPKG = Use the "`<VERSION>-<RELEASE>-x86_64.eopkg`" and "`32bit-<VERSION>-<RELEASE>-x86_64.eopkg`" packages.
    - https://cdn.getsol.us/repo/shannon/
- RPM = Navigate to the "`<MAJOR>.<MINOR>`" version directory first. Then explore "AppStream" and "BaseOS". The "x86_64" repository will contain both "x86_64.rpm" and "i686.rpm" packages.
    - https://vault.almalinux.org/
    - Enterprise Linux (EL) distributions, such as AlamaLinux, sometimes are missing 32-bit packages. Use the Fedora 34 [update](https://archives.fedoraproject.org/pub/archive/fedora/linux/updates/34/Everything/x86_64/Packages/) and [release](https://archives.fedoraproject.org/pub/archive/fedora/linux/releases/34/Everything/x86_64/os/Packages/) archives for compatible packages with EL 9.
- XBPS = There are too many files in the repository to display on a web browser. Use pkgs.org instead to find the exact URL for downloading it.
    - https://repo-default.voidlinux.org/current/

Download the package and then find the checksum with the `sha256sum` command.

Major Linux distributions such as AlmaLinux and Debian provide archives of packages. Most rolling distributions such as Solus and Void Linux do not (one exception is Arch Linux which has the [Arch Linux Archive (ALA)](https://wiki.archlinux.org/title/Arch_Linux_Archive)). In those cases, use the [Internet Archive](https://web.archive.org/) to archive any rolling release package used by Box by using the "Save Page Now" feature. If the error "Save Page Now browser crashed" appears, it can be safely ignored. The archive will still have been saved.
