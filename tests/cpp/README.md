The C++ producer's test set: one public header of each library Lantern
documents, as it stood when its golden was written (`headers/`), and what
the scanner reads from it (`golden/<header>.json`, the entries' JSON form).
The scanner reads them with `PlainComments` (the libraries document with
`//` blocks).

After a deliberate change to the scanner, rewrite the goldens and review
the diff:

    LANTERN_UPDATE_GOLDENS=1 .kiln/out/linux-release/bin/lantern_tests --case 'cpp golden*'
