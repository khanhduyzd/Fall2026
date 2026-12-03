<?php
// Purpose: Store the MySQL connection settings used by the PHP files.
// Keep this file on the server and do not place the password in the ESP8266 code.

date_default_timezone_set('America/Los_Angeles');

$host = "srv630.hstgr.io";
$user = "u153404388_db_DuyPham";
$pass = "J>l0sr7k;";
$db   = "u153404388_DuyPham";

$geminiApiKey = 'put the API key here';
$geminiModel = 'gemini-3.5-flash';

$conn = new mysqli($host, $user, $pass, $db);

if ($conn->connect_error) {
    http_response_code(500);
    die('Database connection failed.');
}

$conn->set_charset('utf8mb4');
?>


