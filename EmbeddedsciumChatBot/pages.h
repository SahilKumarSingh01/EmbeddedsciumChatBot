#pragma once

const char* homepage() {
  return R"rawliteral(
<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="UTF-8">
<title>Embeddedscium WiFi Config</title>
<style>
body {
  margin: 0;
  font-family: 'Segoe UI', Tahoma, Geneva, Verdana, sans-serif;
  background: linear-gradient(135deg,#6a11cb,#2575fc);
  background-size: 400% 400%;
  color: #fff;
  display: flex;
  flex-direction: column;
  align-items: center;
  min-height: 100vh;
  justify-content: center;
  animation: gradientShift 15s ease infinite;
}
@keyframes gradientShift {
  0% {background-position:0% 50%;}
  50% {background-position:100% 50%;}
  100% {background-position:0% 50%;}
}
.logo {
  width: 100px;
  height: 100px;
  background: #ff7f50;
  border-radius: 50%;
  display: flex;
  align-items: center;
  justify-content: center;
  font-size: 60px;
  font-weight: bold;
  color: white;
  margin-bottom: 20px;
  box-shadow: 0 12px 25px rgba(0,0,0,0.4), 0 0 20px #ff7f50aa inset;
  transform: rotate(-5deg);
}
header {
  text-align: center;
  margin-bottom: 35px;
}
header h1 {
  font-size: 3em;
  margin: 0;
  letter-spacing: 1px;
  text-shadow: 0 0 10px #ffd700aa;
}
header p {
  font-size: 1.1em;
  color: #ffd700cc;
  margin-top: 5px;
}
.container {
  background: rgba(0,0,0,0.15);
  backdrop-filter: blur(15px);
  padding: 35px 40px;
  border-radius: 25px;
  box-shadow: 0 15px 30px rgba(0,0,0,0.5);
  width: 360px;
  text-align: center;
  transition: transform 0.3s, box-shadow 0.3s;
}
.container:hover {
  transform: translateY(-8px);
  box-shadow: 0 20px 40px rgba(0,0,0,0.6);
}
input {
  width: 100%;
  padding: 14px;
  margin: 12px 0;
  border-radius: 12px;
  border: none;
  outline: none;
  font-size: 1em;
  background: rgba(255,255,255,0.1);
  color: #fff;
  transition: 0.3s;
}
input:focus { background: rgba(255,255,255,0.2); }
input[type=submit] {
  background: #ff7f50;
  color: #fff;
  cursor: pointer;
  font-weight: bold;
  font-size: 1.1em;
  transition: 0.3s, box-shadow 0.3s;
}
input[type=submit]:hover { 
  background: #ff6347; 
  box-shadow: 0 0 15px #ff7f50, 0 8px 15px rgba(0,0,0,0.3);
}
a {
  color: #ffd700;
  text-decoration: none;
  font-weight: bold;
  transition: 0.3s;
}
a:hover { color: #ffcf33; }
.tagline {
  font-size: 0.95em;
  margin-top: 12px;
  color: #b0e0e6bb;
  font-style: italic;
  text-shadow: 0 0 6px #b0e0e6aa;
}
</style>
</head>
<body>
<div class="logo">E</div>
<header>
  <h1>Embeddedscium</h1>
  <p>Your ESP32 AI Assistant & IoT Config Portal</p>
  <div class="tagline">Speak only when the blue LED is on, interrupt with the IR sensor</div>
</header>
<div class="container">
  <h2>Configure WiFi</h2>
  <form method="POST" action="/save">
    <input type="text" name="ssid" placeholder="SSID" required><br>
    <input type="password" name="pass" placeholder="Password" required><br>
    <input type="submit" value="Save">
  </form>
  <p><a href="/about">About</a></p>
</div>
</body>
</html>
)rawliteral";
}

const char* savepage() {
  return R"rawliteral(
<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="UTF-8">
<title>WiFi Saved</title>
<style>
body {
  margin: 0;
  font-family: 'Segoe UI', Tahoma, Geneva, Verdana, sans-serif;
  background: linear-gradient(135deg,#2575fc,#6a11cb);
  background-size: 400% 400%;
  color: #fff;
  display: flex;
  justify-content: center;
  align-items: center;
  min-height: 100vh;
  animation: gradientShift 15s ease infinite;
}
@keyframes gradientShift {
  0% {background-position:0% 50%;}
  50% {background-position:100% 50%;}
  100% {background-position:0% 50%;}
}
.container {
  background: rgba(0,0,0,0.15);
  backdrop-filter: blur(15px);
  padding: 30px 35px;
  border-radius: 25px;
  box-shadow: 0 15px 30px rgba(0,0,0,0.5);
  width: 320px;
  text-align: center;
  transition: transform 0.3s, box-shadow 0.3s;
}
.container:hover {
  transform: translateY(-8px);
  box-shadow: 0 20px 40px rgba(0,0,0,0.6);
}
a {
  color: #ffd700;
  text-decoration: none;
  font-weight: bold;
  transition: 0.3s;
}
a:hover { color: #ffcf33; }
h2 { text-shadow: 0 0 8px #ffd700aa; }
</style>
</head>
<body>
<div class="container">
  <h2>WiFi Saved!</h2>
  <p>The ESP32 is reconnecting to your network.</p>
  <p><a href="/">Back to Home</a></p>
</div>
</body>
</html>
)rawliteral";
}

const char* aboutpage() {
  return R"rawliteral(
<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="UTF-8">
<title>About Embeddedscium</title>
<style>
body {
  margin: 0;
  font-family: 'Segoe UI', Tahoma, Geneva, Verdana, sans-serif;
  background: linear-gradient(135deg,#ff7f50,#ff6347);
  background-size: 400% 400%;
  color: #fff;
  display: flex;
  justify-content: center;
  align-items: center;
  min-height: 100vh;
  animation: gradientShift 15s ease infinite;
}
@keyframes gradientShift {
  0% {background-position:0% 50%;}
  50% {background-position:100% 50%;}
  100% {background-position:0% 50%;}
}
.container {
  background: rgba(0,0,0,0.15);
  backdrop-filter: blur(15px);
  padding: 35px 40px;
  border-radius: 25px;
  box-shadow: 0 15px 30px rgba(0,0,0,0.5);
  width: 370px;
  text-align: center;
  transition: transform 0.3s, box-shadow 0.3s;
}
.container:hover {
  transform: translateY(-8px);
  box-shadow: 0 20px 40px rgba(0,0,0,0.6);
}
.logo {
  width: 70px;
  height: 70px;
  background: #ff7f50;
  border-radius: 50%;
  display: flex;
  align-items: center;
  justify-content: center;
  font-size: 45px;
  font-weight: bold;
  color: white;
  margin: 0 auto 20px auto;
  box-shadow: 0 12px 25px rgba(0,0,0,0.4), 0 0 15px #ff7f50aa inset;
}
h2 { margin-bottom: 15px; text-shadow: 0 0 8px #ffd700aa; }
p { font-size: 1em; line-height: 1.5em; margin-bottom: 15px; text-shadow: 0 0 3px #fff; }
ul {
  text-align: left;
  margin: 10px auto;
  padding-left: 20px;
}
li { margin-bottom: 8px; }
a {
  color: #ffd700;
  text-decoration: none;
  font-weight: bold;
  transition: 0.3s;
}
a:hover { color: #ffcf33; }
</style>
</head>
<body>
<div class="container">
  <div class="logo">E</div>
  <h2>About Embeddedscium</h2>
  <p>Embeddedscium is your ESP32 AI assistant. It hears, speaks, and helps you manage IoT tasks.</p>
  <p>How to use:</p>
  <ul>
    <li>Speak only when the <b>blue LED</b> is ON.</li>
    <li>Interrupt speech anytime using the <b>IR sensor</b>.</li>
    <li>Configure WiFi to connect your ESP32 to the network.</li>
    <li>The assistant remembers recent conversations for context.</li>
  </ul>
  <p>Enjoy your embedded AI experience!</p>
  <p><a href="/">Back to Home</a></p>
</div>
</body>
</html>
)rawliteral";
}
