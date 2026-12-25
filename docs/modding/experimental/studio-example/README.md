# A scene and an encounter, made by commands

`make.jsonl` holds the commands that make what [the guide](../studio-guide.md) makes by hand, in a copy of the example
pack [small-flight](../../../../packs/examples/small-flight/README.md):

- `fly_by`, an eight-second scene: the courier flies past a camera behind it, then the camera cuts to show the courier
  and the warden together.
- `ambush`, an encounter at Gaunt: two raiders wait ahead and attack at once.

It holds no words for the player and copies nothing of the pack's. Each line is one command, as
`starspeed-studio <pack> session` reads them. From the folder that holds `starspeed-studio`, on Linux:

```
cp -r packs/examples/small-flight my-pack
./starspeed-studio my-pack session < docs/modding/experimental/studio-example/make.jsonl
./starspeed --data my-pack --scene3d fly_by --args '{"system": 0}'
./starspeed --data my-pack --encounter ambush
```

On Windows, in the Command Prompt:

```
xcopy /E /I packs\examples\small-flight my-pack
starspeed-studio my-pack session < docs\modding\experimental\studio-example\make.jsonl
starspeed --data my-pack --scene3d fly_by --args "{\"system\": 0}"
starspeed --data my-pack --encounter ambush
```

Every line of the answer should begin `{"ok":true`. Running it twice on the same folder fails at the first line,
because the scene is already there: start again from a new copy.
