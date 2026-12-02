# Android's own org.json

`org/json/*.java` is AOSP libcore's `json/src/main/java/org/json` exactly as published (Apache-2.0, the headers kept), from
https://android.googlesource.com/platform/libcore branch `android14-release`, commit `4ce63484144d6e245ad55e7a0027ea075cbd804c`.
The companion runs on it as on the phone (and as under Robolectric): duplicate keys keep the last value, numbers print as
Android's, `JSONException` is checked. The three annotation packages beside it are source-only stand-ins for AOSP's.
