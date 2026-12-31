# Guide

How to use Transfuse, on one page. [The website](https://transfuseapp.com/docs/) has the same guide with pictures, one page for each subject.

## Keyboard shortcuts

On Windows and Linux, press Ctrl instead of Command.

| Keys | Does |
|---|---|
| Return in the address, or Command-Return anywhere | Sends |
| Command-N | Starts a new request |
| Command-S | Saves now. Changes to a saved request are also saved by themselves. |
| Command-F | [Finds text](#find-text) in the reply or in the request |
| Command-D | [Duplicates the request](#duplicate-or-delete-a-request) |
| Command-L | Goes to the address |
| Command-K | Goes to Search. Return opens the first request it finds. |
| Command-J, Command-Shift-J | Opens the next or the previous request |
| Command-comma | Opens Settings |
| Command-plus, Command-minus | Zooms in and out |
| Command-0 | Zooms back to 100% |
| Escape | Closes the search. Otherwise it cancels the request. It leaves an open WebSocket alone. |

To change the ones with Command:

1. Open Settings.
2. Under Shortcuts, click Change beside the action.
3. Press the new keys together with Command, or with Ctrl on Windows and Linux. Escape cancels.

- **Which keys work:** a letter, a number, a sign or Return. You can add Shift to a letter or Return.
- **Which don't:** keys that another action has, keys for editing text such as Command-C, and keys that the system uses for the window. The app says why.
- **Going back:** click Put all back.

Return in the address always sends.

## Folders

1. To put a request in a folder, type the folder in its name: `Shop/Users/List`. The folder is made for you.
2. To start a new request in a folder, click `+` beside the folder.
3. To find a request, type part of its name, folder or address in Search.

Click the three dots beside a folder to change it:

- **Rename or move:** type another name and click Rename. A `/` puts it into another folder, such as `Shop/Orders`. Its variables, sign-in and requests move along.
- **Sign-in:** choose one for all requests in the folder. See [One sign-in for a folder](#one-sign-in-for-a-folder).
- **Delete folder:** click it twice. Everything in the folder goes, also files that aren't requests. [Undo](#duplicate-or-delete-a-request) brings it back until you close the app.

Folders are real folders in `~/Transfuse`. You can also change them in Finder or your file manager, then open Transfuse again.

## Duplicate or delete a request

- **Duplicate:** click More at the top and choose Duplicate, or press Command-D. The copy is in the same folder. Type its new name.
- **Delete:** click Delete twice.
- **Undo:** after you delete a request or a folder, click Undo at the bottom of the list. Only the last one comes back, and only until you close the app.

## History

1. Click History at the bottom of the list. It shows the last 200 requests you sent from the window, the newest first, with their status.
2. Click one to open it as it was when you sent it. If the saved request has changed since, it opens as a new request.
3. To clear the history or turn it off, open Settings.

The history is one file on your computer, `~/Transfuse/.history`, in plain text. It holds requests as you typed them, so `{{names}}` stay names, but a token typed into a header is in it. Deleting a saved request doesn't remove it from the history. Replies and requests from AI tools aren't kept there, and neither is a body over 100 KB.

## Cookies

When a server sets a cookie, Transfuse keeps it and sends it back to that server with your next requests. This also works in a run of a folder, so a request that signs in can come first.

1. To see the cookies, open Settings and click Network. Click `×` beside one to remove it, or Clear to remove all of them.
2. To stop keeping cookies, turn off the switch. This also removes them.
3. To send a cookie of your own, add a `Cookie` header to the request. Then only that one is sent, and cookies from the reply aren't kept.

The cookies are in one file, `~/Transfuse/.cookies`, in plain text. They can sign someone in as you, so don't share that file. Only your user account can read it on Mac and Linux. [AI tools](#use-it-from-ai-tools), [WebSockets](#websockets) and [gRPC](#grpc) don't use these cookies.

## Proxy

1. Open Settings and type the address of the proxy, such as `http://proxy.example.com:8080`. It can start with `http://`, `https://` or `socks5://`, and needs a port.
2. If the proxy wants a name and password, put them in front: `http://name:password@proxy.example.com:8080`. Write `%25` for a `%`, and `%3A` for a `:` in the name.
3. To stop using it, empty the field.

- Requests, folder runs, requests from AI tools, OAuth 2.0 tokens and the [update check](#updates) go through the proxy. The page where you sign in opens in your browser, which has its own settings.
- **WebSockets and gRPC don't use the proxy.** They connect directly.
- `localhost`, `127.0.0.1` and `[::1]` are always reached directly.
- With `socks5://`, your computer looks up the names of servers. Write `socks5h://` to let the proxy do that.
- If the address isn't right, nothing is sent. The app doesn't go around the proxy.
- The address is kept in `~/Transfuse/.proxy`, in plain text, with its password. Only your user account can read it on Mac and Linux.
- If the field is empty, `curl` still follows variables such as `HTTPS_PROXY`, if your system sets them for the app.

## Client certificates

Some servers only talk to someone who has a certificate. To use yours:

1. Open Settings and click Add beside Client certificates.
2. Type the host, such as `api.example.com`. Add a port, such as `api.example.com:8443`, to use the certificate only there.
3. Choose the certificate file. If the key is in a file of its own, choose that too.
4. If the file has a passphrase, type it.

| | Certificate files that work |
|---|---|
| **Mac** and **Linux** | `.p12` or `.pfx`, or a PEM file with its key in the same file or in another one |
| **Windows** | `.p12` or `.pfx` only |

To make a `.p12` file from PEM files, run `openssl pkcs12 -export -in cert.pem -inkey key.pem -out cert.p12`.

- The certificate is used only for the host you typed, also when that host gives out OAuth 2.0 tokens. Subdomains need their own.
- Redirects from that host aren't followed, because `curl` would show the certificate to the next server too. You see the redirect as the reply.
- WebSockets and gRPC don't use it, and Copy as curl leaves it out.
- An AI tool uses it when it sends a saved request to that host, but not for a request that isn't saved. It can't add a certificate. An import only adds one from a [shared file](#share-requests), and only if you tick it.
- The files stay where they are. Those from a shared file are in `~/Transfuse/.certs`. Their paths and the passphrases are in `~/Transfuse/.certificates`, in plain text. Only your user account can read it on Mac and Linux.
- On Windows, the first request puts a copy in the certificate store of your user account, under the name Transfuse, because `curl` can only use it from there. Windows protects its key. Removing the certificate in Settings removes the copy.

## Find a setting

Settings has six groups: Look, Text, Shortcuts, Requests, Network and App. To find a setting in any of them, type a word in Search settings, such as `proxy` or `dark`.

## Light and dark

1. Open Settings.
2. Beside Appearance, choose System, Light or Dark.

System is chosen at first. The app then follows your computer, also while it is open. On Linux, the app asks the desktop when its window opens and each time you come back to it. If the desktop doesn't answer, the app is dark.

## Zoom and text size

- **Zoom** makes everything in the window larger or smaller, from 80% to 140%. Press Command and `+` or `-`, and Command-0 to go back to 100%. On Windows and Linux it is Ctrl.
- **Text size** changes only the text of requests and replies.

Both are in Settings too, and the app remembers them.

## Colour and font

1. Open Settings.
2. Beside Colour, click a colour, or type one of your own, such as `#0e7490`. It is for the button that sends, the caret and selected text. The colours of methods, statuses and errors stay the same. If your own colour is too bright for white letters, the button gets a darker shade of it.
3. Beside Font, type the name of a fixed-width font on your computer, such as `Menlo`, `Consolas` or `DejaVu Sans Mono`. It is for the text of requests and replies. Empty the field to go back to the built-in font.

If there is no font with that name, or its letters aren't equally wide, the app says so and uses the built-in one.

## How text is shown

These are in Settings, for the text of requests and replies:

- **Wrap long lines** shows a long line on as many rows as it needs, so you don't have to scroll sideways. It is off at first.
- **Line numbers** can be turned off.
- **Indentation** is 2 spaces, 4 spaces or a tab. It is what the Tab key types, and how replies are laid out.
- **Compact layout** makes rows and lines less high, so more of them fit.
- **Lay out replies** puts each part of a JSON, XML or HTML reply on its own line. Turn it off to start with Raw, the text as the server sent it. Save always keeps the exact bytes.

## New requests, time limit and start

These are in Settings too:

- **Headers for new requests.** Open a request that has the headers you want, open Settings and click Use the open request's. New requests then start with the same headers. They are kept as plain text. Checks and saved values aren't taken along.
- **Time limit** stops a request that has no complete reply after 10 seconds, 30 seconds, 1 minute or 5 minutes. At first there is none. It ends event streams too, and it also counts for AI tools and `transfuse run`. WebSockets and gRPC don't use it.
- **At the start** says whether the app opens with a new request or with the one that was open last.
- **Reset settings** puts the look, shortcuts, text, new requests, time limit and start back as they were at first. Your requests, history, cookies, proxy, certificates and folder stay.

## Use another folder

Requests are kept in `~/Transfuse` at first. To use another folder, such as one that you sync or share with git:

1. Open Settings and click Requests.
2. Beside Saved requests, click Use another and choose the folder.

While there are no requests yet, you can also click Change under the empty list.

The app shows the requests in that folder from then on. AI tools and `transfuse run` use it too, but an AI tool that is already running has to be started again.

- **Your requests don't move.** They stay in the old folder. To take them along, copy the files yourself.
- **Your settings go along**, unless the folder has settings of its own.
- **Don't share everything.** The history, cookies, tokens, proxy and certificates are in this folder too, in files that start with a dot. With git, add these lines to `.gitignore`: `/.secrets.env`, `/.history`, `/.cookies*`, `/.tokens`, `/.proxy`, `/.certificates`, `/.certs`, `/.headers`, `/.deleted`, `.sign-in` (imports add these lines automatically and keep anything already in `.gitignore`).
- **Going back:** click Use ~/Transfuse.

The folder has to be one for requests, so the app refuses your whole home folder.

If the folder is gone when the app starts, for example because a disk isn't connected, the app says so and shows `~/Transfuse`.

## Share requests

1. Open a request and click Share at the top. For a whole folder, click the run button beside it and then Share, or choose Whole folder in the Share pop-up.
2. Tick what else goes into the file. Everything is off at first.
3. Click Save file, and send the file to someone.

They click Import and pick it. The file is a Postman collection (v2.1), so Postman and other apps that read those can import it too.

The page only lists what there is to share, with how many:

| | What goes along when it is ticked |
|---|---|
| **Passwords and tokens in requests** | The ones typed into sign-ins, headers, addresses and bodies. Without a tick, these places are empty. |
| **Secret variables** | The values of variables with a name such as `token` or `api_key`. Without a tick, only the names go along. |
| **Saved sign-ins** | The OAuth 2.0 tokens of these requests |
| **Cookies** | The ones for the hosts of these requests |
| **History** | What you sent from these requests. Without the first tick, its passwords are left out too. |
| **Proxy** | Its address, with its name and password |
| **Certificates** | The ones for the hosts of these requests, with their keys and passphrases |

- **Look before you share.** Transfuse knows a secret by its name or place. It can't tell that a word in the middle of a body is one.
- Anyone who has a file with ticked things can use them, for example to sign in as you.
- Variables that the requests use always go along. `{{names}}` stay names.
- WebSocket and gRPC requests stay out. The page names them.
- A form goes along without its files. The other person chooses their own.
- Postman ignores the last five. It also doesn't show query rows that are off, and checks. They come back in Transfuse.

When you import a file that has any of the last five, Transfuse adds the requests first and then asks about each of the others. Only add them if you know who made the file. Cookies and certificates are only taken for the hosts of the requests in it.

To work on the same requests as a team, [use a folder that you share with git](#use-another-folder).

## Back up and restore

1. Open Settings.
2. Beside Backup, click Save a backup and choose where to keep it.

The backup is one `.zip` file with your requests, variables, history and settings. It is good for moving to another computer too.

To restore one, click Restore, pick the file and click Restore again.

- **What changes:** requests and settings that are in the backup replace the ones you have. Requests that aren't in it stay.
- **Going back:** before anything changes, the app saves a backup of what you have now in `~/Transfuse`. Its name starts with `Before restoring`.
- **Keep it private.** A backup can hold passwords and tokens that you typed into requests, variables or the proxy.
- **Only restore a backup you made yourself.** Its requests can name files of your computer to send, and its settings can name a proxy.
- **What isn't in it:** cookies, the tokens of OAuth 2.0, and files that your requests send. Sign in again, and copy those files yourself.

## Resize the parts of the window

- To make the list wider or narrower, drag the line to its right.
- To give the request or the reply more room, drag the line between them.
- To change the size of the window, drag its edges.

Each part has a smallest size. The app remembers the sizes in `~/Transfuse/.layout`. To go back to the first ones, close the app and delete that file.

## Run a folder

1. Click the play button beside a folder. Transfuse shows what it will send.
2. Click Run. Every request in the folder and its subfolders is sent, one after another, with the environment in use.
3. Look at the list. A request failed if it got no reply, a status of 400 or higher, or a failed [check](#check-a-reply). Click one to open it.

Requests are sent in the order of their names, folder by folder. To change the order, put numbers in front, such as `1 Sign in` and `2 List`. A run really sends everything, so a `DELETE` in the folder deletes. To use a token from the first reply in the others, see [Use a value from a reply](#use-a-value-from-a-reply).

To also check what is in the replies, add [checks](#check-a-reply), or let an [AI tool](#use-it-from-ai-tools) run the folder and judge them.

## Run a folder with a data file

Transfuse can run a folder once for each row of a CSV or JSON file, for example to try 50 users.

1. Click the play button beside a folder.
2. Click "Choose a CSV or JSON file" and pick the file.
3. Write the names of its columns in your requests, such as `{{email}}`.
4. Check how many requests will be sent, and click Run.

The list shows each row when it is done, with the requests that failed in it. Click Stop to end the run early.

**CSV:** the first line has the names, and values are separated by commas. Put a value in quotes if it has a comma, a quote or a line break in it, and write a quote inside as two. Save the file as UTF-8. An empty value is filled in as nothing.

**JSON:** the file is a list of objects, such as `[{"email": "ada@example.com", "age": 36}]`, and its name ends in `.json`. Numbers, `true`, `false` and `null` are filled in as they are written, and lists and objects as JSON.

- A file can have 10,000 rows and 10 MB. It is read when you choose it, so choose it again after you change it.
- A column wins over an environment and the values of folders. A value that a [reply](#use-a-value-from-a-reply) saves while a row runs wins over a column. It is gone when the row ends, so the next row can't use it by mistake.
- The requests of these runs aren't kept in the history, because they would push everything else out.
- A column can be part of the path of a file that is uploaded, such as `@/Users/ada/{{photo}}`. Use only data files that you trust for that.

## Mock server

A mock server answers in place of your real API, with replies that you choose. Use it to build an app before the API is ready, or to try an answer that is hard to get, such as an error.

First, give your requests an example reply:

1. Open a request and click Example, beside the reply.
2. Type a status and a body. If the real API works already, send the request and click Use the last reply.

Then start the server:

1. Click the play button beside a folder, and then Start in the Mock server line.
2. Use the address that it shows, such as `http://localhost:4010`, in your app in place of the real one.

The requests that your app sends are listed there. The server stops when you click Stop or close Transfuse. You can also start it [from the command line](#run-from-the-command-line).

- **Which example is used:** the method and the path have to be the same. A part such as `{{id}}` fits anything, so `/users/{{id}}` answers `/users/5`. If several requests fit, the one with the most equal parts is used, then the one with the most equal query parameters.
- **The start of the path:** if `{{host}}` is `https://api.example.com/v1`, both `/v1/users` and `/users` work.
- **Without an example:** a request that fits but has no example gives a status of 501, and one that nothing fits gives 404. The reply says why.
- **Who can use it:** only programs on your computer. Web pages can read the replies if they come from `localhost` or from your own network, such as `192.168.1.4`. Other websites can't.
- **Imports:** [Postman](#import-from-postman) and [OpenAPI](#import-from-openapi) files bring their examples along.
- **In the file:** the example is kept with the request, in lines that start with `# @example` and `# |`. It is never sent. It is kept as plain text, so take out secrets first. An example can be up to 1 MB.
- It doesn't check what your app sends, and it always gives the same reply. gRPC, WebSockets and event streams aren't answered.

## Use a value from a reply

For example, sign in with one request and send its token with the others.

1. Open the request whose reply has the value, and click Variables.
2. At the bottom, under "Save from the reply of this request", type a name such as `token`.
3. Beside it, type where the value is. In a JSON reply, that is a path such as `data.token` or `users[0].id`. The first item of a list is `[0]`. For a header of the reply, type `header` and its name, such as `header ETag`.
4. Send the request.
5. Write `{{token}}` in the address, a header or the body of other requests. It works when you send one, and in a run of a folder.

**If you send a request before its value is there,** the app names the request that you have to send first.

**If the value isn't in the reply,** the app says so above it. In a run, the request counts as failed. The old value is dropped, also if the request itself fails, so it isn't sent by mistake.

**Where values are kept:** only in memory. They are gone when you close the app, and no file has them. They belong to the environment that was in use, so switching to another one and sending a request drops them.

**Which value is used:** a value from a reply wins over an environment and the values of folders with the same name.

A value from a reply is filled in as it is. If it has `{{names}}` or line breaks in it, it can't bring in your other values or add headers. It also can't choose which file is uploaded.

The rule is kept with the request, as a line such as `# @set token = data.token` among its headers. You can also write it there yourself. Such lines aren't sent. An import, a pasted curl command and an AI tool can't bring rules with them. A name with a dot or a bracket in it can't be used in a path.

## Go back to a reply

When you open another request and come back, the last reply is still there, with its headers, what was sent and its checks. So you can copy an ID or a token from one reply into the next request. To have that done for you, see [Use a value from a reply](#use-a-value-from-a-reply).

- If you changed the request or the environment since, the app says so above the reply.
- Replies are only kept in memory, up to 8 MB in all. The oldest go first, and all of them are gone when you close the app. Errors, messages of WebSockets and the replies of a folder run aren't kept.

## Look at a reply in another way

Under a reply, choose how to show it. The request isn't sent again.

- **Formatted** lays JSON, XML and HTML out, with each value or element on its own line. Text inside an element stays together. Other text stays as it is, and so does XML with a mistake in it.
- **Raw** is the text as the server sent it.
- **Hex** shows the bytes: where each row starts, the bytes, and the letters among them. It also works for a reply that isn't text, such as an image. It shows the first 256 KB.
- **Base64** shows the bytes as one long line of letters, to copy an image or another file into JSON or a web page. It works for replies up to 10 MB.

To see only a part of a JSON reply, type its path in Filter, beside these:

- `users[0].name` is the name of the first user.
- `users[].name` is a list with the name of every user. Users without a name are left out.

The filter stays when you send again. Clear it to see all of the reply.

Copy takes what you see. Save always keeps the exact bytes that came. Your choice stays until you open another request. Replies from gRPC, WebSockets and event streams don't have this.

## See where the time went

Click the time above the reply. A line shows how long each part took: finding the address of the server (DNS), the connection, its encryption, waiting for the first byte, and the download. After a redirect, the time of the requests before it comes first. Click the time again to hide the line.

## Find text

1. Press Command-F, or Ctrl-F on Windows and Linux.
2. Type what you look for. The app marks every place where it is, shows how many there are, and goes to the first one.
3. Press Return for the next one and Shift-Return for the one before. After the last one it starts again at the top.
4. Press Escape or click Done to close the search.

- **Where it looks:** in the reply. Click in the body, the headers or another text of the request first to search there instead.
- **Selected text:** select a word before you press Command-F to search for it.
- **Capital letters:** `id` also finds `ID`.
- **New replies:** the search stays open when you send again, and looks in the new reply.

## Collapse parts of JSON

Click the arrow beside a line that ends in `{` or `[` to collapse what is in it. Click the arrow or the dots to open it again. It works in the reply and in the body of the request.

- **Nothing is lost:** Copy, Save and Send still use all of the text.
- **Searching:** a hit in a collapsed part opens it. So does moving the caret into it.
- **JSON on one line:** choose Formatted under the reply first. A body that you write on one line has no arrows.

A new reply starts with everything open.

## See what was sent

If a server doesn't answer as you expect, look at the request that it got. In Postman, this is in the Console.

1. Send the request.
2. Click Sent, beside the reply.

The tab shows the address, every header and the body, with the values of `{{names}}` filled in. Headers that `curl` adds itself are in it too, such as `Host` and `Content-Length`. If the server redirects, or the sign-in needs more than one request, you see all of them in order. The tab also works if no reply came. If there was no connection, it says that nothing was sent.

**Passwords and tokens are hidden,** so you can share a picture of it. Transfuse goes by the name of a header, a cookie, a part of the address or a field in the body, such as `Authorization` or `password`. A secret under another name is shown, so look before you share. A `{{name}}` that has no value stays as it is, because that is often the mistake.

WebSockets, gRPC calls and runs of a folder don't have this tab. To get the values as well, click More and choose Copy as curl.

## Check a reply

A check says what the reply of a request has to be like. You need no scripts.

1. Open the request and click Checks.
2. Write one check in each field, such as `status is 200`.
3. Send the request. The app says above the reply what failed, or that all checks passed.

| Write first | To look at |
|---|---|
| `status` | The status, such as `200` |
| `time` | How long the reply took, in milliseconds |
| `body` | The whole body, as text |
| `header ETag` | A header of the reply |
| `data.id` or `users[0].name` | A value in a JSON reply |

| Then | It passes if the value |
|---|---|
| `is 200` | is the same |
| `is not draft` | is something else |
| `contains @example.com` | has this text in it |
| `above 5`, `below 500` | is a larger or a smaller number |
| `exists`, `is missing` | is in the reply, or isn't |

- **In a run:** a request with a failed check counts as failed. This also works with a [data file](#run-a-folder-with-a-data-file) and [on the command line](#run-from-the-command-line).
- **When an error is right:** a status of 400 or higher usually counts as failed. With a check such as `status is 404`, that status counts as good.
- **Variables:** you can use `{{names}}`, such as `data.email is {{email}}`.
- **Exact text:** capital letters matter. Put the value in quotes if it starts or ends with a space, or is empty, such as `name is ""`.

Checks are kept with the request, as lines such as `# @check status is 200` among its headers. They aren't sent.

## Run from the command line

The app is also a command, for a terminal, a CI job or cron. It opens no window and needs no display.

```
transfuse run Shop                          # a folder
transfuse run "Shop/List users"             # one request
transfuse run Shop --env Production         # with an environment
transfuse run Shop --data users.csv         # once for each row of a file
transfuse run Smoke.run                     # requests in an order of your own
transfuse run Shop --bail                   # stops after the first request that fails
transfuse run Shop --report results.xml     # also saves the results, as JUnit or JSON
transfuse run Shop --dir ./api              # requests from another folder than ~/Transfuse
transfuse mock Shop                         # a mock server for a folder
transfuse --help
```

On a Mac, the program is inside the app. To give it a short name, run this once. If there is no `/usr/local/bin`, make it first.

```
sudo ln -s /Applications/Transfuse.app/Contents/MacOS/transfuse /usr/local/bin/transfuse
```

It prints a line for each request, and a summary:

```
ok    200  GET  Shop/1 Sign in  132 ms
FAIL  404  GET  Shop/2 List  41 ms
2 requests, 1 failed. Environment: Local
```

- **Exit code:** 0 if everything went well, 1 if a request failed, and 2 if the command itself was wrong, such as a folder that isn't there. A request failed if it got no reply within a minute, a status of 400 or higher, a gRPC status other than 0, a failed [check](#check-a-reply), or a reply without a value that it should [save](#use-a-value-from-a-reply).
- **Environment:** without `--env`, it is the one you chose in the window.
- **Folder or request:** if both have the same name, `Shop` is the request and `Shop/` is the folder.
- **Secrets:** it never prints headers, bodies or addresses. A failed [check](#check-a-reply) prints the one value that it looked at, up to 80 characters. It leaves that out if it is the whole body, or if the name looks like a token or a password. In an error message, it hides values from replies and values whose name looks like a token or a password.
- **OAuth 2.0:** it can get and renew tokens, but it never opens a browser. A request that needs one fails and says so. Tokens are kept in `.tokens` in the folder with the requests.
- **Proxy and client certificates:** it uses the ones from Settings. They are read from the folder with the requests, so `--dir` uses that folder's.
- **gRPC:** it makes your saved [gRPC](#grpc) calls too, and shows their gRPC status, such as `ok    0 OK  gRPC  Shop/Get`. If a call gets many messages, it stops after 30 seconds or about 100 KB, and what came by then is the reply.
- **Cookies:** it doesn't use or keep any. If an API signs in with a cookie, run the folder in the window.
- **In Git:** if the folder with the requests is in a repository, add `.tokens`, `.cookies`, `.proxy`, `.certificates`, `.certs`, `.history`, `.deleted`, `.sign-in` and any `.env` file with secrets to `.gitignore`.
- **Mock server:** `transfuse mock Shop` answers on port 4010, or on the next free one, until you press Ctrl-C. `--port 5000` chooses another. It prints a line for each request, and reads your files again when they change.
- It never looks for updates and doesn't add to the history.

### In an order of your own

A folder is sent in the order of its names. For another order, or for requests from more than one folder, write a list:

1. Make a text file in `~/Transfuse`, or in the folder you use with `--dir`. Its name ends in `.run`, such as `Smoke.run`.
2. Write the name of one request on each line, as the app shows it. A line that starts with `#` is a comment.
3. Add `cleanup` after a request that should be sent last, such as one that deletes what the others made.
4. Run it with `transfuse run Smoke.run`.

```
# Buys something and removes it again
Shop/Sign in
Shop/Orders/Create
Shop/Orders/Read
Shop/Orders/Delete  cleanup
```

- **After a failure**, the run goes on, so you see everything that is wrong. Add `--bail` to stop at the first failure. That helps when the other requests need the one that failed, such as a sign-in. Requests with `cleanup` are still sent.
- With `--data`, the whole list is sent for each row. `--bail` then also leaves out the rows that come after.
- If a name in the list is wrong, nothing is sent, and the command says which line it is.
- A backup includes these lists. The window doesn't show them.

### Reports

`--report results.xml` saves the results as JUnit, which most CI services can show. `--report results.json` saves them as JSON. The folder for the file has to be there already.

A report has the name, status, time and result of each request, and what was wrong. It has the same [limits for secrets](#run-from-the-command-line) as the lines in the terminal, so there are no headers or bodies in it.

### In GitHub Actions

Keep your requests in the repository, for example in `api/`. Get secrets from GitHub, and write them to an environment just for the job.

```yaml
name: API
on: push
jobs:
  api:
    runs-on: ubuntu-24.04
    steps:
      - uses: actions/checkout@v4
      - name: Get Transfuse
        run: |
          sudo apt-get update
          sudo apt-get install -y libwayland-client0 libxkbcommon0 libxcb1 libxcb-randr0 libharfbuzz0b libfontconfig1 libfreetype6
          curl -fsSL https://github.com/s-kris/transfuse/releases/latest/download/transfuse-linux-x86_64.tar.gz | tar xz -C "$RUNNER_TEMP"
      - name: Run the Shop folder
        env:
          TOKEN: ${{ secrets.API_TOKEN }}
        run: |
          printf 'host=https://staging.example.com\ntoken=%s\n' "$TOKEN" > api/CI.env
          "$RUNNER_TEMP/transfuse/transfuse" run Shop --dir api --env CI
```

On Linux, the program needs these libraries to start, although it shows no window.

### With cron

This runs a folder every morning at 7 and keeps the results in a file.

```
0 7 * * * /usr/local/bin/transfuse run Shop --env Production >> "$HOME/transfuse.log" 2>&1
```

### On Windows

`Transfuse.exe` is an app with a window, so terminals treat it differently: they don't wait for it to end. Start it like this, so the terminal waits and gets the exit code.

- **PowerShell:** `.\Transfuse.exe run Shop | Out-Host`, and then read `$LASTEXITCODE`.
- **Command Prompt:** `start /b /wait "" Transfuse.exe run Shop`, and then read `%ERRORLEVEL%`. In a `.bat` file, `Transfuse.exe run Shop` is enough.

Without that, the results still show, but after the next prompt. Sending them to a file or another program works as usual.

## Queries, forms and files

The Query tab shows the part of the address after `?` as a table. Type in the empty row to add one. Clear a row's box to switch it off without losing it, or click `×` to remove it.

To add many at once, paste them into an empty Name box. It takes `page=1&limit=20`, a whole address, one row a line as `name: value` or `name=value`, and two columns from a spreadsheet. In a list with one row a line, a row that starts with `//` is added switched off. Copy all copies the rows in the same way, as Postman's bulk edit does. This also works for forms.

The methods include `QUERY`, which asks for something with a body.

The menu in the Body tab chooses the kind of body:

- **Text:** JSON or any other text.
- **Form:** rows of names and values, sent as `application/x-www-form-urlencoded`.
- **Form with files:** rows sent as `multipart/form-data`. Click File in a row to choose a file.
- **File:** the whole body is one file.
- **GraphQL:** a query, and its variables as JSON. See [GraphQL](#graphql).

To lay out JSON in the body, click Format. It keeps `{{names}}` and doesn't change any value. Undo takes it back.

Only the path of a file is saved, so the file has to stay where it is. In the `.http` file, a form with files has one row a line, such as `name=Ada` or `photo=@/Users/ada/cat.png`. A body from a file is `< /Users/ada/cat.png`.

## GraphQL

1. In the menu in the Body tab, choose GraphQL. The method becomes POST.
2. Write the query in the upper half, and its variables in the lower half as JSON, such as `{"id": 1}`.
3. If the query has more than one operation, choose the one to send in the second menu.
4. Send the request.

`{{names}}` work in both halves. If the variables aren't a JSON object, the request isn't sent and the app says so.

In the `.http` file, the body is the JSON that is sent, and the line `# @graphql` in the headers marks it. Without that line, the app shows the body as text.

## curl commands

To make a request from a command, paste it into the address. It starts a new request, and the one that was open stays as it is. The app lists anything it left out. Files are always left out, so choose them again under Body.

To copy a request as a command, click More at the top and choose Copy as curl. The command has the values of your environment and your sign-in in it, so check it for passwords and tokens before you share it. If an OAuth 2.0 sign-in has no token yet, the command says `TOKEN` in its place. The command is for Bash and similar shells. On Windows, use it in Git Bash or WSL.

## Copy as JavaScript or Python

Click More at the top and choose Copy as JavaScript or Copy as Python. The code has your values and your sign-in in it, like a copied curl command.

- **JavaScript** uses `fetch`. A form with files or a body from a file needs Node.
- **Python** uses the `requests` package.

If the language can't do something, such as an AWS signature, a comment at the top says so.

## Certificates and redirects of one request

A server on your own computer often has a certificate that nobody else trusts. The reply then shows an error about the certificate.

1. Click Send without checking it, under the error. You can also click More at the top and choose Don't check certificates.
2. To check again, click More and choose Check certificates.

This is only for the open request, and a line above the reply reminds you of it. Without the check, someone between you and the server could read and change what you send, so use it only for servers you know. A request that you import never brings this with it.

To see a redirect in place of the page it leads to, click More and choose Don't follow redirects.

Both are kept with the request, as the lines `# @insecure` and `# @no-redirect` among its headers. WebSockets and gRPC don't have them.

## WebSockets

1. Type an address that starts with `wss://` or `ws://`, and click Connect.
2. Write a message in the Message tab. Command-Return sends it.
3. Read the messages on the right. `>` marks one that you sent, and `<` one that came.
4. Click Disconnect when you are done. Opening another request also closes the connection.

Headers, variables and sign-ins with a token, a password or OAuth 2.0 work as they do for other requests. Digest, NTLM and AWS sign-ins don't, and neither do cookies, the proxy and client certificates from Settings. If the server wants a protocol, add it under Headers, such as `Sec-WebSocket-Protocol: graphql-transport-ws`.

The address, the headers and the last message are saved with the request. The messages that came are not, so copy them if you want to keep them. Data that isn't text is shown as its first 32 bytes, and a message can be up to 64 MB.

A folder run leaves WebSockets out, and AI tools can't open them.

`wss://` is encrypted, and the server's certificate is checked. Your system's own programs do this: Perl on a Mac, PowerShell on Windows and OpenSSL on Linux.

## gRPC

1. Type the address of the server, with `grpcs://` if it uses encryption and `grpc://` if it doesn't. For example, `grpc://localhost:50051`.
2. Click Find methods in the Message tab, and choose one. The app writes a message with all its fields for you to fill in.
3. Click Send. The reply is shown as JSON, with the gRPC status, such as `0 OK` or `5 NOT_FOUND`.

Find methods asks the server, which has to list its own methods. This is called server reflection, and many servers have it off. If yours has, use its `.proto` file:

1. Click Use a .proto file in the Message tab, and choose the file that has the `service` in it.
2. Choose a method and send, as before.

The app reads the file again each time you send, so changes to it count right away. It looks for the files that yours imports in the same folder, and then in each folder above it. Google's own files, such as `google/protobuf/timestamp.proto`, are built in. The place of the file is kept with the request, as a line in Headers that isn't sent: `# @proto /code/shop.proto`. To go back, open the list of methods and choose Ask the server instead.

All four kinds of calls work. If a method takes or gives many messages, they are listed on the right as they come, like those of a [WebSocket](#websockets). Send message sends one more, and Finish says that it was the last. Stop ends a call that is still going.

Headers are sent as metadata. Variables, checks, saved values and sign-ins with a token, a password or OAuth 2.0 work as they do for other requests. Digest, NTLM and AWS sign-ins don't, and neither do cookies, the proxy and client certificates from Settings.

- 64-bit numbers are text in the JSON, such as `"42"`, and bytes are Base64. That is how gRPC's own JSON does it.
- gRPC doesn't send a field that is `0`, `false` or empty, so the reply leaves it out.
- Times and durations show as `seconds` and `nanos`.
- A message that you send can be up to 4 MB, and one that comes up to 64 MB. Compressed messages aren't read.
- A folder run in the window leaves gRPC out. [`transfuse run`](#run-from-the-command-line) and [AI tools](#use-it-from-ai-tools) can make these calls.

Your system does the encryption and checks the server's certificate: Perl on a Mac, Schannel on Windows and OpenSSL on Linux.

## Event streams

Some servers send a reply bit by bit, as events. Many AI services do this while they write an answer. It is also called server-sent events, or SSE.

1. Send the request as usual. If the reply is an event stream, the app shows each event when it comes.
2. Click Stop, or press Escape, to end it. What came stays, and you can save it.

Each line has the time, the name of the event if it has one, and its data. Save keeps exactly what the server sent.

In a run of a folder, on the command line and from an AI tool, a stream that doesn't end is stopped after the time that a request can take. What came until then counts as the reply. The app doesn't connect again when a stream ends.

## Environments and variables

1. Click the menu at the top right and choose New environment.
2. Give it a name and write one value a line, such as `host=api.example.com`.
3. Use the value in an address, header or body as `{{host}}`.
4. To switch, choose another environment from the same menu.

When you type `{{`, the app lists the names that fit, with their values. Press Return or Tab to take one, or click it. The values of names such as `password` or `token` aren't shown.

Values are filled in when you send. The saved request keeps `{{host}}`. If an address or a header uses a name without a value, the request isn't sent and the app says which name it is. A body is sent as it is, because brackets can be a part of it, and the app says so above the reply.

The app makes these values itself. They have the same names as in Postman, and each place gets a new one every time you send:

| Name | Value |
|---|---|
| `{{$guid}}`, `{{$randomUUID}}` | A random ID, such as `6f1c2a3e-9b4d-4e8f-a1b2-c3d4e5f60718` |
| `{{$timestamp}}` | The seconds since 1970 |
| `{{$isoTimestamp}}` | The date and time, such as `2026-12-31T09:30:00.000Z` |
| `{{$randomInt}}` | A number from 0 to 1000 |

A folder can have values of its own, and so can all requests together. Choose which ones to edit in the Variables tab. If a name has more than one value, the closest one is used, in this order:

1. A [value from a reply](#use-a-value-from-a-reply).
2. A column of a [data file](#run-a-folder-with-a-data-file).
3. A folder inside another folder.
4. The environment.
5. The top folder, which is the collection in an import.
6. All requests.

In a header, `Authorization: Basic name:password` is encoded for you, so `Basic {{name}}:{{password}}` works too.

Environments are `.env` files in `~/Transfuse`, and the values of a folder are in its `variables.env`. A line that starts with `#` is off.

## Sign-ins

1. Open the Auth tab of a request and choose the kind: Bearer token, Basic, Digest, NTLM, AWS signature or OAuth 2.0.
2. Fill in the fields. Each one can use a value such as `{{password}}`.
3. Send the request.

The sign-in is kept as an `Authorization` line in the headers. You can also write it there yourself.

OAuth 2.0 gets its token in one of three ways: with the app's own ID and secret, with a name and password, or in your browser. For the browser:

1. In your app's settings at the sign-in service, allow the callback `http://localhost:8425/callback`. To use another port, change Callback in the Auth tab. It has to be an address on this computer.
2. Send the request. Your browser opens the sign-in page.
3. Sign in. The request is then sent by itself.

The token is used until it runs out, and is then renewed. To get a new one sooner, click Sign out in the Auth tab. Tokens are kept in `~/Transfuse/.tokens`, as plain text that only your user account can read on Mac and Linux.

On Windows, NTLM is sent as Negotiate, because the curl of newer Windows has no NTLM of its own. A server that accepts only NTLM, and not Negotiate, refuses it.

If a service needs more settings, add them to the line in Headers, such as `audience=https://api.example.com`.

### One sign-in for a folder

1. Click the three dots beside the folder.
2. Choose the kind of sign-in and fill in the fields.

Every request in the folder and in the folders inside it now signs in this way.

- **A request with a sign-in of its own** uses that one.
- **A request that shouldn't sign in:** open its Auth tab and choose No sign-in. To use the one of the folder again, choose Like the folder in the same menu.
- **Two folders with a sign-in:** the closest one is used.
- **AI tools:** a request that an AI tool saves in the folder doesn't use its sign-in.

It is kept in the file `.sign-in` in that folder, as plain text. Don't share that file if a token is typed into it. A value such as `{{token}}` keeps the token out of it.

## Size and memory

Postman 12.42.3 and Transfuse, on the same machine for each system. The sizes are from Transfuse 0.25.0 and the memory is from 0.1.0, from 29 to 31 December 2026.

| | Transfuse | Postman |
|---|---|---|
| **Mac**, installed | 2.05 MB | 502 MB |
| **Mac**, memory when idle | 59 MB | about 400 MB |
| **Windows**, installed | 2.9 MB | 583 MB |
| **Windows**, memory when idle | 82 MB | 361 MB |
| **Linux**, installed | 5.5 MB | 580 MB |
| **Linux**, memory when idle | 162 MB | 556 MB |

- Postman was on its first screen, before any request. It also does far more than Transfuse, and that is part of the difference.
- Most of Transfuse's memory is the window's own pixels, so a larger window uses more.
- The Mac is a real one with a Retina screen. Windows and Linux ran on GitHub's machines, which have no graphics card and draw in software. Both apps use more memory that way.
- On Linux, 2.9 MB of the app is `wgpu-native`, the graphics library that Blood's windows need there.
- Memory is the "Footprint" on the Mac, the private working set on Windows and the proportional set size on Linux.

## Windows and Linux

![Transfuse on Windows](windows.png)

![Transfuse on Linux](linux.png)

- **Windows** needs Windows 10 or 11 on x64, which come with curl. The app isn't signed, so Windows warns about it.
- **Linux** needs x64, `curl`, a Vulkan driver, FreeType, HarfBuzz and Fontconfig. Import, Save and choosing files also need `zenity`, and WebSockets and gRPC need `openssl` and `bash`. Text in other languages needs a font that has its letters, such as Noto Sans. For Chinese, Japanese and Korean, use Noto Sans Mono CJK. Colour emoji show as boxes.
- The Platforms workflow on GitHub uses the app on both like a person would. It sends requests, opens a WebSocket, makes gRPC calls, pastes a body, copies a reply, imports a collection through the system's file dialog and checks that closing the window saves. We have not tried it on other Windows or Linux computers.

## Import from Postman

1. In Postman, open the menu beside a collection, choose Export and save the JSON file. The v2.0 and v2.1 formats work.
2. In Transfuse, click Import and pick that file.

To bring all your collections at once:

1. In Postman, open Settings, Account settings, Account, Export Data. Choose collections and environments, then Request Data Export. In a team, only admins can do this.
2. Postman emails you a link to a zip file. The link works for two days.
3. In Transfuse, click Import and pick the zip. You don't need to unpack it.

Each collection becomes a folder, and its own folders stay as they are. Its variables are kept with the folder, and global variables apply to all requests. Environments come across from a backup, or from an environment you export by itself. Bearer, Basic, API key, Digest, NTLM, AWS and OAuth 2.0 sign-ins come across. Tokens don't always, so OAuth 2.0 may ask you to sign in again. Headers that were switched off are kept as lines that start with `#`, which aren't sent.

Forms with files come across without the files. Choose each one again under Body, so that a collection from someone else can't send your files.

Typed secrets are moved into `.secrets.env` in the requests folder (readable only by you and skipped by backups) with `{{name}}` left in their place, so the requests send the same values without committing secrets in `.http` or `variables.env` files. Recognized: sign-ins (Bearer, Basic, Digest, NTLM, AWS, OAuth 2.0), headers, cookies and URL query parameters whose names look like secrets (for example `auth`, `token`, `key`, `secret`, `cookie`, `pass`, `pwd`, `jwt`, `bearer`, `session`, `signature` or `credential`), passwords in URLs, shared/global variables with those names, and form, multipart and JSON fields ending in `password`, `passwd`, `secret`, `token`, `apikey`, `privatekey` or `pwd`. Not recognized: secrets stored under ordinary names, raw text or XML bodies, mock examples, and imported environment files (environments already live in their own `.env` files).

The first example of each request comes across, for a [mock server](#mock-server).

Scripts, other kinds of sign-in and Postman's history don't come across. The app lists the requests that need a look.

## Import from Bruno

1. In Transfuse, click Import and open your collection's folder.
2. Pick `opencollection.yml`. In an older collection, pick `bruno.json`. A single YAML file exported from Bruno works too.

Folders, inherited headers and sign-ins, variables and environments come across. That includes Digest, NTLM, AWS and OAuth 2.0. Secrets don't, because Bruno keeps them outside the collection.

Forms with files come across, and you choose each file again under Body.

Scripts, tests, gRPC, WebSocket and other kinds of sign-in are left out. The app lists what it skipped. It doesn't change your Bruno files.

## Import from OpenAPI

1. Click Import.
2. Pick the `.yaml` or `.json` file that describes the API. OpenAPI 3.0, 3.1 and Swagger 2.0 work.
3. Open Variables for the new folder. Check `baseUrl`, and fill in the values that the app lists, such as `bearerToken`.

The API becomes a folder, with a folder in it for each tag and a request for each operation.

- Parameters in the path become `{{names}}`. The query parameters and headers that the API needs are on. The others are there too, but switched off.
- The body is the example in the file. Without one, the app makes one from the schema.
- The reply for when it goes well becomes the example of the request, for a [mock server](#mock-server).
- Bearer, Basic, Digest, API key and OAuth 2.0 sign-ins are set up without their secrets. For other kinds, get a token yourself and put it in `bearerToken`.
- If the API has more than one server, the first is used. The others are in the folder's variables as lines that start with `#`.

The app reads only the file you pick. If a part is in another file or on the web, the app leaves it out and lists it. Put everything in one file first, with a tool such as `redocly bundle`.

If the API changes, import the file again. It gets a new folder, and your requests stay as they are.

## Use it from AI tools

Transfuse is also an MCP server. Claude Code, Cursor and other AI tools can list, read, send and save requests with it, and run whole folders. Open the app once first, so your system lets it run.

For Claude Code on a Mac, with the app in Applications:

```
claude mcp add transfuse -- /Applications/Transfuse.app/Contents/MacOS/transfuse mcp
```

For other tools, add this to their MCP settings. On Windows and Linux, use the path of `Transfuse.exe` or `transfuse`.

```json
{
  "mcpServers": {
    "transfuse": {
      "command": "/Applications/Transfuse.app/Contents/MacOS/transfuse",
      "args": ["mcp"]
    }
  }
}
```

- **Checking an API:** ask for it in your own words, such as "I changed the users API. Run the Shop folder in Transfuse and tell me what broke." The AI tool sends the whole folder, reads the start of each reply and judges it. A long run is split into parts.
- **Environments:** requests are sent with the environment you chose in the window. The AI tool sees its name and can't switch it.
- **Your sign-ins:** the AI tool can send a saved request with its sign-in, but Transfuse hides the values of headers and address parts that look like tokens or passwords. It doesn't hide secrets in a body, or ones the server repeats in its reply. The AI tool can't save a request that uses a variable whose name looks like a token or password.
- **Cookies:** requests from the AI tool never use the cookies that Transfuse keeps, and don't add any. The values of `Cookie` and `Set-Cookie` headers are hidden.
- **Values from replies:** a rule that you added, such as saving a token, also works when the AI tool sends that request. The value stays until the AI tool closes Transfuse. Your [checks](#check-a-reply) work too, and the AI tool sees how they went. The AI tool can't add rules, or save a request that uses such a value.
- **Requests can change data.** A saved `DELETE` really deletes, also in a run of a folder. Let your AI tool ask you before it sends.
- **gRPC:** the AI tool can send your saved [gRPC](#grpc) calls, also in a run of a folder, and make new ones. It can ask a server for its methods and messages if the server lists them. If it doesn't, save a request with its `.proto` file first, because the AI tool can't choose a file itself. A stream is stopped after 30 seconds or about 100 KB, and the AI tool gets what came until then.
- **Uploads:** the AI tool can send a saved request that has a file you chose. It can't add a file itself.
- **Files:** the AI tool could still open `~/Transfuse` itself if you let it read your files.
- **OAuth 2.0:** the AI tool can send a saved request that you have signed in to. If it needs your browser, it is told to ask you. It can't add an OAuth 2.0 sign-in itself.
- Requests that an AI tool saves show up in the window the next time you open the app. It never replaces a saved request.

## Updates

Once a day, the app asks `transfuseapp.com` if there is a new version. If there is, a button at the bottom of the list opens its download page. Nothing is installed by itself.

- **What it sends:** the version of the app, the system (`mac`, `windows` or `linux`), whether this is its first check of the day, the week or the last four weeks, and how many requests were sent since the last check. It never says what the requests were or where they went. There is no number or name that stands for you or your computer.
- **What we keep:** how many checks came in each day, and the total of the requests. That tells us how much Transfuse is used. We don't store your internet address.
- **Only the updates:** open Settings, click App and turn off "Share anonymous usage statistics". The app then only asks for the newest version. It leaves out everything in the list above, and the check isn't counted.
- **Turning it off:** turn off "Look for updates automatically" there. Then nothing is sent. The app explains the check the first time it opens, with a link to these settings, and doesn't check before you have had a chance to turn it off.
- **Checking yourself:** open Settings and click Check now. This works with the daily check off too. It only asks for the newest version, says nothing about your app, and isn't counted.
- **AI tools:** the MCP server never checks.

The code of both sides is in [src/update.blood](../src/update.blood) and [updates/worker.js](../updates/worker.js).

## Good to know

- **No tracking.** The app goes online only for requests that you or your AI tools send, for the sign-ins you set up, and for a daily [update check](#updates) that you can turn off. The daily check reports how many requests were sent, and nothing about them. You can turn off that report by itself.
- Files in `~/Transfuse` are plain text. A token in a header or an environment is stored as you typed it, and so are [cookies](#cookies), the password of a [proxy](#proxy) and the passphrase of a [client certificate](#client-certificates).
- An address without `http://` or `https://` uses `https`, or `http` for this Mac.
- A body without a `Content-Type` header is sent as JSON if it starts with `{` or `[`, and as plain text otherwise.
- Redirects are followed for GET, HEAD and POST, unless you [turn that off](#certificates-and-redirects-of-one-request). Other methods show the redirect, and so do hosts with a client certificate.
- Copy as curl leaves out the cookies and the proxy.
- A reply can be up to 256 MB. Text can be in UTF-8 or in the encoding that the server names, such as `windows-1256`. Replies that aren't text are only shown as [bytes](#look-at-a-reply-in-another-way). To open one in another app, click Save beside Copy and choose where to keep it. Save writes exactly what the server sent, also for JSON that the window lays out.
- A request body that you type can be up to 9 MB. Files can be larger.
- It has no sync and no test scripts. To give requests to someone else, [share them as a file](#share-requests).

## How it is made

The app's own code is Blood. It relies on three things that are not:

- The system's `curl` program sends the requests. Blood's own TLS is early and unaudited, so it isn't used. The address, headers and body go to curl through a pipe, so they don't show in the list of running programs.
- For WebSockets, Blood packs and unpacks the messages. A short script in [src/pipe.blood](../src/pipe.blood) carries them over the encrypted connection, in Perl on a Mac and PowerShell on Windows. On Linux, `openssl` and `bash` do it.
- gRPC works the same way, with Blood's HTTP/2 code. On Windows, PowerShell can't set up encryption for HTTP/2, so the app starts itself once more for it, with [src/pipe_win.c](../src/pipe_win.c).
- Blood's `ui` package draws the window. Its lowest layer is Objective-C on the Mac and C on Windows and Linux. [src/window_mac.m](../src/window_mac.m) adds the Settings menu and the double-click on a Mac, sees when the system goes light or dark, and makes shortcuts work with every keyboard layout. [src/field_mouse.blood](../src/field_mouse.blood) selects text in fields with the mouse.

## Build and test

You need Blood 0.0.25 and a Clang newer than Apple's version 16 ([anomalyco/blood#1926](https://github.com/anomalyco/blood/issues/1926)). Put it in `.toolchain/` or set `BLOOD_CC`.

For an app as small as the released one, run [tools/toolchain.sh](../tools/toolchain.sh) on a Mac with Apple silicon. It downloads 1.5 GB and puts LLVM's Clang and linker in `.toolchain/`. The build then also needs `python3`, for [tools/pack-shaders.py](../tools/pack-shaders.py). Without that linker the app works the same and is about 0.4 MB larger.

On Windows and Linux, the released app also has changes to how Blood's `ui` package draws text, so Persian, Arabic, Hebrew and other languages look right. They are in [tools/text](../tools/text), and [tools/patch-text.py](../tools/patch-text.py) puts them in. See [platforms.yml](../.github/workflows/platforms.yml) for the whole build.

```sh
tools/bundle.sh   # makes build/Transfuse.app
blood test
```

The live tests send real requests to a small server:

```sh
python3 tests/server.py &
TRANSFUSE_LIVE=1 blood test
python3 tests/cli.py build/Transfuse.app/Contents/MacOS/transfuse   # the command line, also needs the gRPC servers below
python3 tests/mcp.py build/Transfuse.app/Contents/MacOS/transfuse   # AI tools, also needs the gRPC servers below
```

The gRPC tests need Go for their servers:

```sh
sh tests/grpc/run.sh &
TRANSFUSE_GRPC="$PWD/tests/grpc" blood test
```

The app is built without the source lines that a crash would name, because they take 0.2 MB. For a build that names them, take `--strip-blame` out of `tools/bundle.sh`.

To build for Windows and Linux, run the Platforms workflow on GitHub and download its files. It also makes the installers, with `tools/setup.nsi`, `tools/setup.wxs` and `tools/pack-linux.sh`. For Linux, `tools/wgpu.sh` builds the graphics library with only what the app uses.

## Make a release

1. Change the version in `package.blood`, `src/mcp.blood`, `src/net.blood`, `src/update.blood` and `tools/bundle.sh`. In `src/update_tests.blood`, use the version after it.
2. In `CHANGELOG.md`, start each new entry with the version, such as `**0.24.0:**`.
3. Push this to `main`. Then push the tag: `git tag v0.24.0 && git push origin v0.24.0`.
4. Wait for the [Release workflow](../.github/workflows/release.yml). It stops if a version is wrong, or if a test fails on Linux, Windows or Apple silicon. Look at the pictures it keeps.
5. On a Mac with macOS 27, run `sh tools/sign-draft.sh v0.24.0`. It makes the Mac app 18 KB smaller, because GitHub's machines reserve more space for its signature.
6. Open the draft on the Releases page, edit its text, and publish it.

Nobody sees the release before step 6. If a job fails by chance, choose Re-run failed jobs. To try the workflow without a draft, run it by hand on GitHub. The text about the downloads is in [tools/release.md](../tools/release.md).
