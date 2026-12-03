<?php
// Purpose: Retrieve recent eating records, ask Gemini for an analysis,
// and return the analysis to the dashboard.

header('Content-Type: application/json');
require_once __DIR__ . '/config.php';

if (empty($geminiApiKey) ||
    $geminiApiKey === 'YOUR_GEMINI_API_KEY') {
    http_response_code(500);

    echo json_encode([
    'success' => false,
    'error' => 'Gemini request failed.',
    'http_code' => $httpCode,
    'details' => $responseBody
]);

    exit;
}

$stmt = $conn->prepare(
    "SELECT timestamp, duration_s, ate_g
     FROM FeedingEvents
     WHERE code = 1
     ORDER BY timestamp DESC
     LIMIT 20"
);
$stmt->execute();
$result = $stmt->get_result();

$records = [];
while ($row = $result->fetch_assoc()) {
    $records[] = [
        'timestamp' => $row['timestamp'],
        'duration_s' => (int)$row['duration_s'],
        'ate_g' => (float)$row['ate_g'],
        'speed_g_s' => (int)$row['duration_s'] > 0
            ? round((float)$row['ate_g'] / (int)$row['duration_s'], 3)
            : 0
    ];
}
$stmt->close();

if (count($records) === 0) {
    http_response_code(400);
    echo json_encode([
        'success' => false,
        'error' => 'There are not enough eating records to analyze.'
    ]);
    exit;
}

$latest = $records[0];
$previous = array_slice($records, 1);

function averageField(array $rows, string $field): float {
    if (count($rows) === 0) return 0.0;
    $sum = 0.0;
    foreach ($rows as $row) $sum += (float)$row[$field];
    return $sum / count($rows);
}

$previousAverage = [
    'duration_s' => averageField($previous, 'duration_s'),
    'ate_g' => averageField($previous, 'ate_g'),
    'speed_g_s' => averageField($previous, 'speed_g_s')
];

$prompt = "Analyzing a pet feeding monitor from the collected data.\n\n";
$prompt .= "Compare the latest eating event with the average of the previous eating events.\n";
$prompt .= "Latest event: " . json_encode($latest) . "\n";
$prompt .= "Previous average: " . json_encode($previousAverage) . "\n";
$prompt .= "Recent records: " . json_encode($records) . "\n\n";
$prompt .= "Return a short, easy-to-understand response with exactly this format:\n";
$prompt .= "Analysis: two or three sentences comparing duration, food consumed, and eating speed.\n";
$prompt .= "Do not diagnose a medical condition. Recommend continued monitoring if unusual.";
$prompt .= "Status: NORMAL or UNUSUAL\n";

$payload = json_encode([
    'contents' => [[
        'parts' => [[
            'text' => $prompt
        ]]
    ]]
]);

$url = 'https://generativelanguage.googleapis.com/v1beta/models/'
     . rawurlencode($geminiModel) . ':generateContent';
     
$ch = curl_init($url);
curl_setopt_array($ch, [
    CURLOPT_POST => true,
    CURLOPT_POSTFIELDS => $payload,
    CURLOPT_RETURNTRANSFER => true,
    CURLOPT_TIMEOUT => 30,
    CURLOPT_HTTPHEADER => [
        'Content-Type: application/json',
        'x-goog-api-key: ' . $geminiApiKey
    ]
]);

$responseBody = false;
$curlError = '';
$httpCode = 0;

for ($attempt = 0; $attempt < 3; $attempt++) {
    $responseBody = curl_exec($ch);
    $curlError = curl_error($ch);
    $httpCode = (int)curl_getinfo($ch, CURLINFO_HTTP_CODE);

    if ($httpCode != 503) {
        break;
    }

    curl_reset($ch);
    curl_setopt_array($ch, [
        CURLOPT_URL => $url,
        CURLOPT_POST => true,
        CURLOPT_POSTFIELDS => $payload,
        CURLOPT_RETURNTRANSFER => true,
        CURLOPT_TIMEOUT => 30,
        CURLOPT_HTTPHEADER => [
            'Content-Type: application/json',
            'x-goog-api-key: ' . $geminiApiKey
        ]
    ]);

    sleep(2);
}

curl_close($ch);

if ($responseBody === false || $curlError !== '') {
    http_response_code(502);
    echo json_encode([
        'success' => false,
        'error' => 'AI analysis is currently unavailable. Please try again.'
    ]);
    exit;
}

$response = json_decode($responseBody, true);

if ($httpCode < 200 || $httpCode >= 300 || !is_array($response)) {
    echo json_encode([
        'success' => false,
        'http_code' => $httpCode,
        'details' => $responseBody
    ]);
    exit;
}

$analysisText = '';

foreach (($response['candidates'][0]['content']['parts'] ?? []) as $part) {
    if (isset($part['text'])) {
        $analysisText .= $part['text'];
    }
}

if ($analysisText === '') {
    http_response_code(502);

    echo json_encode([
        'success' => false,
        'error' => 'Gemini returned no readable text.',
        'details' => $response
    ]);

    exit;
}

echo json_encode([
    'success' => true,
    'analysis' => trim($analysisText),
    'latest' => $latest,
    'previous_average' => $previousAverage
]);
?>
