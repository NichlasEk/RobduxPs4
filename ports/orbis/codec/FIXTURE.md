# Original H.264 fixture

This fixture contains two original constant-color 16x16 YUV420P frames, no game
or client data. Frame zero has Y/U/V values 81/90/240; frame one 145/54/34.
Each frame has 256 Y, 64 U and 64 V bytes. The raw frames were encoded with:

```
ffmpeg -hide_banner -loglevel error -y -f rawvideo -pixel_format yuv420p \
  -video_size 16x16 -framerate 1 -i build/codec-input.yuv \
  -c:v libx264 -qp 0 -preset ultrafast \
  -x264-params keyint=1:bframes=0:aud=1 -f h264 build/codec-fixture.h264
```

The resulting Annex B stream SHA-256 is
`330f63eaf7d52c691c11bf36cdf40c1096aafc5b624e50420a0941604eddaa7c`.
It was split at access-unit delimiters into 1162 and 574 byte packets in
fixture.h. Independent host FFmpeg decode matched the original raw bytes.
The probes compare every plane byte and both presentation timestamps, rather
than simply accepting a decoder success result.
