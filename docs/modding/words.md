# Changing the programs' words

Every program here keeps its own words, those it shows and those it prints, in files that can be changed with no new
build: to correct a sentence, or to put the program into another language. The words of a game are not among them: a
pack's are in the pack's files, and the original games' are read from the player's copy.

## The files

They are in folders beside the programs, where the build and a release put them:

- `lang/en.json`: the messages of the game, of `starspeed-pack` and of what the studio shares with them.
- `studio-data/lang/en.json`: the studio's window.
- `studio-data/lang/commands/en.json`: what the studio's commands answer, their errors, and what `describe` says of
  them.

In the source tree they are `lang/en.json`, `app/studio/lang/en.json` and `app/studio/lang/commands/en.json`.

A file is one JSON object, with a text for each key:

    "item.studio_cannot_change_picture_item": "The studio cannot change the picture of an item, because {0}",

- `{0}`, `{1}` and on stand for what the program puts in. They may be moved, repeated or left out.
- An empty text counts as one that is not given. To show nothing, write a space.
- The key stays as it is. Change the text only.
- `\"` is a quotation mark, `\n` a new line and `\\` a backslash. Files are in UTF-8. A game's screens can show only the
  characters its fonts have.

A program reads the files as it starts. A change is seen when it is started again. A new build puts the source tree's
files over those beside the program in the build directory, so make a change that is to stay in the source tree.

## Another language

Put a file of the same form beside each `en.json`, named by its language, such as `de.json`. It need not have every key:
one it has not is shown in English, and so is a file that is not there. Choose it with

- `starspeed --language de ...`, `starspeed-studio --language de ...`, or
- the environment variable `STARSPEED_LANGUAGE=de`, which every program here reads.

The studio's window also takes `window language=de`. The studio starts the game in its own language.

## When a file is wrong

The English words are also built into the programs. A file that is not JSON, that is larger than 16 MB, or that has
something other than a text for a key, is left out whole and the built-in English stands in for it. The program prints a
warning that names the file and says what is wrong with it, and the studio's window shows it too. A language for which
there is no file at all is told in the same way. A program runs without any of the files.

## Recordings

A run that is recorded or replayed (`--record`, `--replay`) and a benchmark use the built-in English and read no file, so
that a recording gives the same pictures on every machine.

## In the code

`core::tr("key", {values})` (`engine/core/words.h`) gives a text, and `studio::tr` one of the studio's own. An error
raised in a script's call is `script::lua_fail(state, "key", {values})` (`engine/script/lua_fail.h`). A new message is a
new line in the file of words, with its key in the code. `tools/lint_words.py`, which `tools/lint.sh` runs, finds a key
with no words and words with no use.

Some texts stay in the code:

- What a program reads and not only a person: names of values and of kinds, what the studio and `starspeed-pack` write
  into a pack's files, and the lines that the studio reads from what the game prints.
- The reports of benchmarks and of the graphics card (`--graphics-report`), and the lines that begin with `graphics:`,
  which are compared between machines.
- Checks of the program's own making, which only a fault in the code can bring out.
