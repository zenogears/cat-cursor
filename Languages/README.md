# Translate Cat Cursor

Every language is one file in this folder.

1. In the app, open the language menu at the top of the window and choose **Create a language…**. (Or copy [`en.json`](en.json) from here.)
2. Fill in the top of the file: the language's own name (`Deutsch`, not `German`), its short code (`de`, `pt-BR`) and your name if you like.
3. Translate the text on the right of each line. Keep the words in `{curly brackets}`: the app puts a name or a number there.
4. Back in the app, choose **Add a language…**.

Lines you leave out are shown in English. `word.…` is what the characters shout, in 10 characters or less. `surprise.names` is a list of pet names with commas in between.

To share it, open a pull request with your file, named after its code, such as `de.json`. `python3 Languages/check.py` finds mistakes.

简体中文 is based on the translation by [ed20000](https://github.com/ed20000).
