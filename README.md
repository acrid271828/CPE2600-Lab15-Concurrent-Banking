# CPE2600-Lab15-Concurrent-Banking

Client and server interation through a TCP socket. A database file stores account balances between runs, and a log file stores timestamped transaction history.

## Managing Multiple Users

To support multiple users logging in, the server listens on the port. When a user connects, it spawns a thread supplied with the csock and client_addr. The spawned thread to manages their transactions while the server keeps listening for a new user. An atomic flag is used to communicate between threads and the main program; the thread reports when it finishes, and that memory location can be filled with a new thread connected to a new user, and the server reports to the thread when SIGINT is received, so the thread can close its socket and return. All transactions are logged in chronological order in `server.log`

## Prerequisites

A `database.csv` file, containing account numbers and their balances, must exist to run the server. Make a copy of `database-template.csv` and rename it to `database.csv`.

## Compile & Run

Compile:
```bash
make
```
or:
```bash
make Server
make Client
```

Run:
```bash
./Server
```
```bash
./Client
```