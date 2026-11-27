# Roadmap

A learning project in C: a console Q&A program that answers questions it knows,
learns new answers from an admin, and remembers them across runs.

## Goal
The program answers a question if it has the answer. If not, the question is saved
as a suggestion. Only admins can add, delete, or update records; regular users can
only ask questions.

## Steps

1. **[DONE] Input trimming**: Extra spaces (e.g. `"42+9 "`) no longer break matching.
2. **[DONE] Persistence**: Question/answer pairs are stored in a file (question line,
   then answer line) using `fopen`/`fgets`/`fputs`.
3. **[SKIPPED] `list` command**: Not useful once the record file grows large.
4. **[DONE] Arithmetic**: Expressions like `3+5` are parsed with `sscanf` and calculated.
5. **[SKIPPED] Dynamic array**: Records are searched directly in the file, so
   `malloc`/`realloc` is not needed.
6. **[DONE] Login and permissions (local prototype)**: Admins log in with a username
   and password from the `yetkililer` file. Not real security yet; moved to the
   server in step 10.
7. **[DONE] `unut` (forget) command, admin only**: Copies every record except the
   deleted one into a temporary file, then replaces the original with `rename`
   (safer than `remove` + `rename`).
8. **[DONE] Answer update, admin only**: Same copy technique; the matching answer is
   replaced instead of skipped.
9. **[POSTPONED] Suggestions and admin approval**: Unknown questions are already written
   to a suggestions file. Admin approval will come after 13.2.
10. **[IN PROGRESS] Server and website**: Records live on a server written in C, and
    other people use the program from a web browser.
    - 10.1 **[DONE]** Separate logic from I/O: an `isle(session, input, output)`
      function and a session struct holding login state.
    - 10.2 **[DONE]** Learn sockets with a separate echo server/client.
    - 10.3 **[DONE]** Line protocol: TCP is a byte stream, so incoming bytes are
      collected in a buffer until `\n`.
    - 10.4 **[DONE]** Connect: server receives a line → `isle()` → sends the reply
      (one or more lines, then an empty line). A C client reads replies byte by byte.
    - 10.5 **[DONE]** Browser: the server speaks HTTP. It reads the question from
      `GET /?soru=...` (URL decoding), skips the headers up to the empty line, and
      returns a small HTML page with a form and the answer.
    - 10.6 **[DONE]** Sessions with cookies: each browser gets an id, and the server keeps one
      session struct per id, so admin login and multi-step flows work in the browser.
    - 10.7 **[DONE]** Security and robustness: random session cookies (`getrandom`,
      HttpOnly, SameSite=Strict), questions sent with POST and a password field, HTML
      escaping of answers (XSS), 400/404/413 for malformed requests, receive timeout,
      no crash on closed connections (`MSG_NOSIGNAL`), hashed admin passwords (`crypt`).
      Concurrent file writes are not an issue yet: the server handles one connection at a time.
    - 10.8 Deployment: a VPS (or home machine + port forwarding), Caddy/nginx in front
      for HTTPS, and the server started automatically.
11. **(Optional) Real database**: SQLite instead of the record file.
12. **Fetching information from the internet**: libcurl and JSON parsing, learned first
    in a separate small project.
13. **"Thinking"**
    - 13.1 **[DONE]** Normalization: `"Ankara kaç harfli?"` and `" ankara kaç harfli"`
      count as the same question (case, punctuation, extra spaces, Turkish UTF-8 characters).
    - 13.2 Generate answers for suggested questions from rules, the internet, or an AI
      model (depends on 12). Answers are drafts that an admin approves in step 9.
