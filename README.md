# basic mind

A small question-and-answer program written in C, built as a learning project. It runs
as a tiny web server: you open it in a browser and ask questions on a web page.

If it knows the answer to a question, it replies. If it doesn't, the question is saved
as a suggestion, and an admin can teach it the answer. The program remembers what it
learns across runs by storing records in a plain text file.

It doesn't "think". It just matches questions to stored answers. The point of the project
is to practice C step by step: file I/O, strings, structs, pointers, sockets, and HTTP.

## Features

- Answers questions it has learned before
- Treats similar questions as the same (case, punctuation, and extra spaces are normalized,
  including Turkish characters)
- Calculates simple arithmetic such as `12 + 7` or `9/3`
- Admin login for teaching (`admin`), deleting (`unut`), and updating (`güncelle`) answers
- Regular users can only ask; unknown questions go to a suggestions file
- Built-in HTTP server written with POSIX sockets, no web framework or external server
- Each browser gets its own session through a random cookie, so admin login and
  multi-step conversations work across page loads

## Security

The server is small, but it covers the basics:

- Session cookies are random 128-bit values (`getrandom`), marked `HttpOnly` and `SameSite=Strict`
- Questions are sent with POST, and the password is typed into a password field, so it
  never appears in the address bar or browser history
- Answers are HTML-escaped before they go on the page (no XSS)
- Admin passwords are stored as hashes (`crypt`, yescrypt), never in plain text
- Malformed or oversized requests get `400`, `404`, or `413`; idle connections time out;
  a client closing the connection early cannot crash the server

## Build and run

Requires gcc and libcrypt on Linux.

    gcc -Wall test_updated.c -o test_updated -lcrypt
    ./test_updated

Then open <http://localhost:3490> in a browser and type a question.

## Setting up an admin

Admin credentials are not included in the repository. First generate a password hash:

    ./test_updated sifre

Then create a file named `yetkililer` next to the program, with two lines per admin:
the username, then the hash printed by the command above.

    myname
    $y$j9T$...

Without this file the program still runs, but nobody can log in as admin.

## Commands

Type these into the question box.

| Command    | Who      | What it does                          |
|------------|----------|---------------------------------------|
| `admin`    | anyone   | Log in as admin (asks for username, then password) |
| `unut`     | admin    | Delete a question and its answer      |
| `güncelle` | admin    | Change the answer to a question       |

When an admin asks a question the program doesn't know, it offers to learn the answer.

## Credits

The C code is written as a learning exercise. The HTML and CSS of the web page (its
layout and styling) were written by an AI coding agent (Claude Code).

## Status

Work in progress. It works on `localhost`; the next step is deploying it so others can
use it over the internet (a server with HTTPS in front). See [ROADMAP.md](ROADMAP.md).
