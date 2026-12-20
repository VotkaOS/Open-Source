<?php
/* vkmirror.php - http:// copy of the VotkaOS libs repository for any PHP web host.
 *
 * VotkaOS has its own network stack but no TLS yet, and GitHub only speaks https://.
 * Upload this file to your host, then in VotkaOS type:
 *
 *     vk mirror http://YOUR-HOST/vkmirror.php/
 *
 * (the file name VotkaOS asks for, such as README.md, is added after the last slash)
 * Only the repository below is served, nothing else.
 */
$repo = 'VotkaOS/libs';
$branch = 'main';

$path = isset($_SERVER['PATH_INFO']) ? $_SERVER['PATH_INFO'] : (isset($_GET['f']) ? $_GET['f'] : '');
$path = ltrim($path, '/');
if ($path === '' || !preg_match('#^[A-Za-z0-9._/-]+$#', $path) || in_array('..', explode('/', $path), true)) {
    http_response_code(404); header('Content-Type: text/plain'); exit('not found');
}
$ctx = stream_context_create(['http' => ['timeout' => 20, 'user_agent' => 'vkmirror/1.0', 'ignore_errors' => true]]);
$data = @file_get_contents("https://raw.githubusercontent.com/$repo/$branch/$path", false, $ctx);
$code = 502;
if (isset($http_response_header[0]) && preg_match('#\s(\d{3})\s#', $http_response_header[0], $m)) $code = (int)$m[1];
if ($data === false || $code !== 200) { http_response_code($code === 404 ? 404 : 502); header('Content-Type: text/plain'); exit('not found'); }
header('Content-Type: application/octet-stream');
header('Content-Length: ' . strlen($data));
echo $data;
