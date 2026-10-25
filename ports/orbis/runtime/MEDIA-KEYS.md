# MediaFormat data symbols

The media provider now exports the ten AMEDIAFORMAT_KEY_* data symbols imported
by this client, in addition to its nine typed metadata operations. These are
addresses of const-char-pointer slots, not direct addresses of string bytes.
The values come from Android's
[NdkMediaFormat.cpp at e2f098935447ca4945946de5cb69db843fe3f003](https://android.googlesource.com/platform/frameworks/av/+/e2f098935447ca4945946de5cb69db843fe3f003/media/ndk/NdkMediaFormat.cpp).
The decoded source SHA-256 is
caf6099f6cda1b50724987ba8fdf83b7ed81d25027bdaa209e98416d134cf508.

The NDK guest imports every data symbol through the real loader, independently
checks its exact key text and uses it to write metadata subsequently read via a
literal key. Existing typed/copy/canary checks still run. Host and two Orbis runs
pass; changing the interval key to incorrect text fails guest case 13. This
validates data relocation and metadata access, not an encoder or decoder.

The real-client diagnostic now refuses AMediaCodec_delete during relocation,
before constructors. All 14 imported AMediaCodec functions remain absent. The
refreshed base host-provider inventory has 136 matches / 440 missing names; it
excludes the separately merged stdio and native graphics tables and is not a
runtime compatibility percentage. Physical PS4 remains untested.
