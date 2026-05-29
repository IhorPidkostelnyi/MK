from fastapi import FastAPI, Query
import sqlite3
import csv
import os
from datetime import datetime

app = FastAPI()

CSV_FILE = "meteo_logs.csv"


def init_db():
    conn = sqlite3.connect("meteo.db")
    cursor = conn.cursor()

    cursor.execute("""
    CREATE TABLE IF NOT EXISTS meteo_data (
        id INTEGER PRIMARY KEY AUTOINCREMENT,
        temperature REAL,
        humidity REAL,
        pressure REAL,
        aqi INTEGER,
        tvoc INTEGER,
        eco2 INTEGER,
        forecast TEXT,
        created_at TIMESTAMP DEFAULT CURRENT_TIMESTAMP
    )
    """)

    conn.commit()
    conn.close()


def save_csv(temperature, humidity, pressure, aqi, tvoc, eco2, forecast):
    file_exists = os.path.exists(CSV_FILE)

    with open(CSV_FILE, "a", newline="", encoding="utf-8") as file:
        writer = csv.writer(file)

        if not file_exists:
            writer.writerow([
                "time",
                "temperature",
                "humidity",
                "pressure",
                "aqi",
                "tvoc",
                "eco2",
                "forecast"
            ])

        writer.writerow([
            datetime.now().strftime("%Y-%m-%d %H:%M:%S"),
            temperature,
            humidity,
            pressure,
            aqi,
            tvoc,
            eco2,
            forecast
        ])


@app.on_event("startup")
def startup():
    init_db()


@app.get("/api/save")
def save_data(
    temperature: float = Query(...),
    humidity: float = Query(...),
    pressure: float = Query(...),
    aqi: int = Query(...),
    tvoc: int = Query(...),
    eco2: int = Query(...),
    forecast: str = Query(...)
):
    conn = sqlite3.connect("meteo.db")
    cursor = conn.cursor()

    cursor.execute("""
    INSERT INTO meteo_data
    (temperature, humidity, pressure, aqi, tvoc, eco2, forecast)
    VALUES (?, ?, ?, ?, ?, ?, ?)
    """, (temperature, humidity, pressure, aqi, tvoc, eco2, forecast))

    conn.commit()
    conn.close()

    save_csv(temperature, humidity, pressure, aqi, tvoc, eco2, forecast)

    return {"status": "ok"}


@app.get("/api/data")
def get_data():
    conn = sqlite3.connect("meteo.db")
    cursor = conn.cursor()

    cursor.execute("""
    SELECT id, temperature, humidity, pressure, aqi, tvoc, eco2, forecast, created_at
    FROM meteo_data
    ORDER BY id DESC
    LIMIT 100
    """)

    rows = cursor.fetchall()
    conn.close()

    return [
        {
            "id": row[0],
            "temperature": row[1],
            "humidity": row[2],
            "pressure": row[3],
            "aqi": row[4],
            "tvoc": row[5],
            "eco2": row[6],
            "forecast": row[7],
            "created_at": row[8],
        }
        for row in rows
    ]