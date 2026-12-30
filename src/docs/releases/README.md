# Publishing a release

1. Raise `LEGACY_VERSIONSTRING` in `src/engine/d_main.cpp`, for example to `alpha7`, and merge it.
2. Start **Actions > Build and Test > Run workflow** on `main`. It runs every test and builds the
   files.
3. Add the notes as `<version>.md` in this folder, for example `v2.0.0-alpha.7.md`. The first line
   names the build, with the number from the address of its page:

   ```
   <!-- build: 52811693659 -->
   ```

4. Press **Actions > Publish release > Run workflow**. Without a version it takes the newest notes.
   *Only check* looks at everything and publishes nothing.

GitHub keeps the files of a build for 30 days. The workflow files (`.github/workflows`) must not
have changed on `main` since that build, or GitHub may refuse to make the tag.
