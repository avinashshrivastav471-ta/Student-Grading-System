STUDENT GRADING SYSTEM  (C backend + HTML/CSS/JavaScript frontend)
===================================================================

FOLDER CONTENTS
  server.c        - C backend (web server + grading logic)
  students.txt    - saved student data (created/updated automatically)
  public/         - web page files (index.html, style.css, script.js)
  run.bat         - one-click run on Windows
  run.sh          - one-click run on Linux / Mac

HOW TO RUN (Windows)
  1. Install gcc (MinGW / Code::Blocks / Dev-C++) if not already installed.
  2. Double-click  run.bat   (it compiles and starts the server and opens the browser)
     OR in Command Prompt, inside this folder:
         gcc server.c -o server.exe -lws2_32
         server.exe
     then open  http://localhost:8080  in your browser.

HOW TO RUN (Linux / Mac)
  ./run.sh     or     gcc server.c -o server && ./server

NOTE: Keep the black server window open while using the web page.
      Press Ctrl+C in that window to stop the server.
      Always run the server from inside this folder.

GRADING RULES
  Each subject is out of 100.  Percentage = Total / 5
  Pass: minimum 40 marks in every subject, otherwise grade F.
  O: 90+   A+: 80+   A: 70+   B: 60+   C: 50+   D: 40+   F: fail
