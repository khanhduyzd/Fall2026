<?php
// Purpose: Receive one ESP8266 feeding event and save it in the FeedingEvents db table.

header('Content-Type: application/json');
require_once __DIR__ . '/config.php';

$input = json_decode(file_get_contents('php://input'), true);

if (!is_array($input) ||
    !isset($input['duration_s']) ||
    !isset($input['ate_g']) ||
    !isset($input['code'])) {
    http_response_code(400);
    echo json_encode(['success' => false, 'error' => 'Missing event fields.']);
    exit;
}

$duration_s = (int)$input['duration_s'];
$ate_g      = (float)$input['ate_g'];
$code       = (int)$input['code'];

// Enforce the assignment's event rules.
if ($code === -1) {
    $duration_s = -1;       // REFILL
} elseif ($code === 1) {
    if ($duration_s < 0 || $ate_g < 0) {
        http_response_code(400);
        echo json_encode(['success' => false, 'error' => 'Invalid ATE values.']);
        exit;
    }
} else {
    http_response_code(400);
    echo json_encode(['success' => false, 'error' => 'Code must be -1 or 1.']);
    exit;
}

$timestamp = date('Y-m-d H:i:s');

$stmt = $conn->prepare(
    'INSERT INTO FeedingEvents (timestamp, duration_s, ate_g, code)
     VALUES (?, ?, ?, ?)'
);
$stmt->bind_param('sidi', $timestamp, $duration_s, $ate_g, $code);

if (!$stmt->execute()) {
    http_response_code(500);
    echo json_encode(['success' => false, 'error' => 'Could not save event.']);
    exit;
}

echo json_encode([
    'success' => true,
    'message' => 'Event saved',
    'event_id' => $stmt->insert_id
]);
?>
