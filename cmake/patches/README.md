# Patches for third-party dependencies

Applied automatically by `template_fetch_git(... PATCHES ...)` right after cloning. The checkout in
`.cache/deps/` carries a hash of the patches in its name, so editing a patch gives a fresh checkout.

Keep this list short and drop a patch as soon as the pinned upstream version contains the fix.

| Patch | Dependency | Why |
|---|---|---|
| `juce-lv2-optional-ports.patch` | JUCE 8.0.15 | JUCE declares the audio ports of non-main buses (e.g. a sidechain) as `lv2:connectionOptional`, but its LV2 wrapper reads them without a null check. Hosts may leave optional ports unconnected (pluginval's LV2 host does), which crashes the plugin. The patch treats an unconnected input port as silence and skips unconnected outputs in the suspended path. Found with pluginval on `ExampleGain` (LV2). |

The patch files contain CRLF line endings, because the patched JUCE files do; `.gitattributes`
keeps git from converting them.
