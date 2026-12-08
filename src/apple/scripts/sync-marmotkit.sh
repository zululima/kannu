#!/bin/sh
# Moves KannuCore to one MarmotKit release: the generated Swift, the privacy manifest, MDK's
# licence and the checksums of both binaries in Package.swift, all from the same release.
# Usage, from the repository root: src/apple/scripts/sync-marmotkit.sh 0.21.0
set -eu

version="${1:?usage: sync-marmotkit.sh <version>}"
package="$(cd "$(dirname "$0")/../KannuCore" && pwd)"
release="https://github.com/marmot-protocol/mdk/releases/download/marmotkit-v${version}"
work="$(mktemp -d)"
cd "$work"

for file in \
    "MarmotKit-${version}.swift" \
    "marmotkit-ios-${version}.checksums.txt" \
    "PrivacyInfo-ios-${version}.xcprivacy" "PrivacyInfo-ios-${version}.xcprivacy.sha256" \
    "PrivacyInfo-macos-${version}.xcprivacy" "PrivacyInfo-macos-${version}.xcprivacy.sha256" \
    "MarmotKitFFI-${version}.xcframework.zip.swiftpm-checksum" \
    "MarmotKitFFI-macos-${version}.xcframework.zip.swiftpm-checksum"
do
    curl --fail --silent --show-error --location --remote-name "${release}/${file}"
done
# The release carries no licence file, so it comes from the release's tag.
curl --fail --silent --show-error --location --output LICENSE \
    "https://raw.githubusercontent.com/marmot-protocol/mdk/marmotkit-v${version}/LICENSE"

shasum -a 256 -c "PrivacyInfo-ios-${version}.xcprivacy.sha256" "PrivacyInfo-macos-${version}.xcprivacy.sha256"
expected="$(awk -v name="MarmotKit-${version}.swift" '$1 == "sha256" && $3 == name { print $2 }' \
    "marmotkit-ios-${version}.checksums.txt")"
actual="$(shasum -a 256 "MarmotKit-${version}.swift" | cut -d' ' -f1)"
if [ -z "$expected" ] || [ "$expected" != "$actual" ]; then
    echo "MarmotKit-${version}.swift does not match the release's checksum" >&2
    exit 1
fi
# The MarmotKit target carries one privacy manifest for both platforms.
if ! cmp -s "PrivacyInfo-ios-${version}.xcprivacy" "PrivacyInfo-macos-${version}.xcprivacy"; then
    echo "The iOS and macOS privacy manifests differ: the MarmotKit target needs one per platform" >&2
    exit 1
fi

ios="$(tr -d '[:space:]' < "MarmotKitFFI-${version}.xcframework.zip.swiftpm-checksum")"
macos="$(tr -d '[:space:]' < "MarmotKitFFI-macos-${version}.xcframework.zip.swiftpm-checksum")"
cp "MarmotKit-${version}.swift" "$package/Sources/MarmotKit/MarmotKit.swift"
cp "PrivacyInfo-ios-${version}.xcprivacy" "$package/Sources/MarmotKit/PrivacyInfo.xcprivacy"
cp LICENSE "$package/Sources/MarmotKit/LICENSE"
sed -i '' \
    -e "s/^let marmotKitVersion = .*/let marmotKitVersion = \"${version}\"/" \
    -e "s/^let marmotKitChecksumIOS = .*/let marmotKitChecksumIOS = \"${ios}\"/" \
    -e "s/^let marmotKitChecksumMacOS = .*/let marmotKitChecksumMacOS = \"${macos}\"/" \
    "$package/Package.swift"
echo "KannuCore is on MarmotKit ${version}"
