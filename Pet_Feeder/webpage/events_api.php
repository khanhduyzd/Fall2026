<?php
// Purpose: Return feeding events and Part 2 statistics as JSON for dashboard.php.

header('Content-Type: application/json');
require_once __DIR__ . '/config.php';

$today = date('Y-m-d');
$sevenDaysAgo = date('Y-m-d', strtotime('-6 days'));

$events = [];
$stmt = $conn->prepare(
    "SELECT event_id, timestamp, duration_s, ate_g, code
     FROM FeedingEvents
     WHERE code = 1
     ORDER BY timestamp ASC"
);
$stmt->execute();
$result = $stmt->get_result();

while ($row = $result->fetch_assoc()) {
    $events[] = [
        'event_id' => (int)$row['event_id'],
        'timestamp' => $row['timestamp'],
        'time' => date('m/d H:i', strtotime($row['timestamp'])),
        'duration_s' => (int)$row['duration_s'],
        'ate_g' => (float)$row['ate_g'],
        'code' => (int)$row['code']
    ];
}
$stmt->close();

// Today's totals.
$stmt = $conn->prepare(
    "SELECT COALESCE(SUM(ate_g), 0) AS food,
            COALESCE(SUM(duration_s), 0) AS duration
     FROM FeedingEvents
     WHERE code = 1 AND DATE(timestamp) = ?"
);
$stmt->bind_param('s', $today);
$stmt->execute();
$todayRow = $stmt->get_result()->fetch_assoc();
$stmt->close();

$todayFood = (float)$todayRow['food'];
$todayDuration = (int)$todayRow['duration'];

// Seven-calendar-day totals, including days with zero consumption.
$stmt = $conn->prepare(
    "SELECT COALESCE(SUM(ate_g), 0) AS food,
            COALESCE(SUM(duration_s), 0) AS duration
     FROM FeedingEvents
     WHERE code = 1 AND DATE(timestamp) >= ? AND DATE(timestamp) <= ?"
);
$stmt->bind_param('ss', $sevenDaysAgo, $today);
$stmt->execute();
$sevenRow = $stmt->get_result()->fetch_assoc();
$stmt->close();

$sevenFood = (float)$sevenRow['food'];
$sevenDuration = (int)$sevenRow['duration'];

echo json_encode([
    'success' => true,
    'events' => $events,
    'stats' => [
        'today_food_g' => round($todayFood, 2),
        'today_speed_g_s' => $todayDuration > 0 ? round($todayFood / $todayDuration, 3) : 0,
        'average_daily_g' => round($sevenFood / 7, 2),
        'average_speed_g_s' => $sevenDuration > 0 ? round($sevenFood / $sevenDuration, 3) : 0
    ]
]);
?>
