# Smart Parking and Vehicle Management System

A software-only college project built with a **C language backend**, HTML, CSS and JavaScript frontend. It manages vehicle entry and exit, parking slot availability, parking history and demo parking charges.

## Features

- Dashboard showing total, available and occupied slots
- 20 parking slots (P01–P20)
- Vehicle registration with number, type, owner and optional phone
- Automatic slot availability validation
- Prevents duplicate active vehicle registration and double-booking a slot
- Vehicle exit processing and fee calculation
- Exit history
- CSV file persistence (records remain after restarting the server)
- Responsive web interface

## Technology

- Backend: C (Winsock on Windows; BSD sockets on Linux)
- Frontend: HTML5, CSS3, JavaScript (Fetch API)
- Storage: CSV files
- No paid services or hardware required

## Requirements

### Windows
- Windows 10/11
- GCC compiler (MinGW-w64, for example through MSYS2)
- Modern web browser

### Linux
- GCC compiler
- POSIX threads and standard C library

## Run on Windows

1. Install GCC/MinGW-w64 and ensure `gcc` is available in Command Prompt.
2. Extract this project ZIP.
3. Open Command Prompt in the extracted project folder.
4. Compile:

   ```bash
   gcc src/server.c -o smart_parking.exe -lws2_32
   ```

5. Start the server:

   ```bash
   smart_parking.exe
   ```

6. Open **http://localhost:8181** in your browser.
7. Keep the terminal window open while using the system. Press `Ctrl+C` to stop it.

## Run on Linux

From the project folder:

```bash
gcc src/server.c -o smart_parking -pthread
./smart_parking
```

Then open **http://localhost:8181**.

## How to use

1. Open the dashboard.
2. Select **Vehicle Entry**.
3. Enter the vehicle registration number, vehicle type, owner name and (optionally) phone number.
4. Choose an available slot and register the vehicle.
5. Open **Parked Vehicles** and select **Record exit** when the vehicle leaves.
6. The system calculates a demo fee, frees the slot and adds the completed session to **Exit History**.

## Demo parking rates

These are example project rates and can be changed in `src/server.c` inside `api_exit()`:

| Vehicle type | Rate |
|---|---:|
| Bike | ₹10 per hour |
| Car | ₹30 per hour |
| Other | ₹50 per hour |

Minimum billing duration is one hour. The system rounds a partial hour up to the next hour.

## Data storage

The application creates a `data` folder automatically:
- `data/vehicles.csv` — all vehicle records
- `data/slots.csv` — current slot status snapshot

Back up the `data` folder before deleting or moving the project. Do not edit the CSV files while the server is running.

## Team contribution suggestion

Agree on responsibilities with your teammate before splitting work. Example split:

- **Member 1:** C backend, vehicle entry/exit logic, CSV storage and testing.
- **Member 2:** HTML/CSS/JavaScript dashboard, forms, slot display and README/screenshots.
- **Both:** Integration, bug fixes, testing and GitHub commits.

Use Git branches or coordinate before editing the same files. Pull the latest changes before starting work.

## Limitations / future improvements

This is a classroom demonstration, not a production parking system. It currently uses a simple local server and CSV storage, has no real user authentication, no payment gateway, no camera/number-plate recognition and no physical sensors. For a larger deployment, add password hashing, stronger HTTP parsing, a database such as SQLite, HTTPS, audit logs and concurrency-safe storage.

## Project structure

```text
smart-parking-vehicle-management/
├── src/
│   └── server.c
├── web/
│   ├── index.html
│   └── assets/
│       ├── app.js
│       └── style.css
├── data/                 # created automatically on first run
├── .gitignore
├── LICENSE
└── README.md
```

## Academic note

This implementation uses C for the backend business logic. The browser interface is built with HTML, CSS and JavaScript because C does not directly create modern web pages. All project functionality is software-based; no Arduino or sensors are required.
