/*
 * ===============================================================
 *  STUDENT GRADING SYSTEM  -  C Backend
 * ===============================================================
 *  - Small web server written in plain C (sockets)
 *  - Serves the web page from the "public" folder
 *  - Provides a simple API for the web page:
 *        GET  /api/students   -> list of all students (JSON)
 *        POST /api/save       -> add a new student / update existing
 *        POST /api/delete     -> delete a student
 *  - Data is stored in a text file: students.txt
 *
 *  Compile (Windows, MinGW gcc):  gcc server.c -o server.exe -lws2_32
 *  Compile (Linux / Mac)       :  gcc server.c -o server
 * ===============================================================
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
  #include <winsock2.h>
  typedef SOCKET sock_t;
  #define CLOSE_SOCKET closesocket
#else
  #include <sys/socket.h>
  #include <netinet/in.h>
  #include <arpa/inet.h>
  #include <unistd.h>
  typedef int sock_t;
  #define CLOSE_SOCKET close
#endif

#define PORT          8080
#define MAX_STUDENTS  500
#define SUBJECTS      5
#define PASS_MARKS    40            /* minimum marks needed in each subject */
#define DATA_FILE     "students.txt"
#define BUF_SIZE      16384

/* ---------------------- Student data ---------------------- */

typedef struct {
    int  roll;
    char name[50];
    int  marks[SUBJECTS];
} Student;

Student students[MAX_STUDENTS];
int     student_count = 0;

/* ---------------------- Grading logic ---------------------- */

int total_marks(Student *s) {
    int i, total = 0;
    for (i = 0; i < SUBJECTS; i++)
        total += s->marks[i];
    return total;
}

float percentage(Student *s) {
    return (float) total_marks(s) / SUBJECTS;   /* each subject is out of 100 */
}

/* Student passes only if every subject has at least PASS_MARKS */
int is_pass(Student *s) {
    int i;
    for (i = 0; i < SUBJECTS; i++)
        if (s->marks[i] < PASS_MARKS)
            return 0;
    return 1;
}

const char *get_grade(Student *s) {
    float p = percentage(s);

    if (!is_pass(s)) return "F";
    if (p >= 90) return "O";
    else if (p >= 80) return "A+";
    else if (p >= 70) return "A";
    else if (p >= 60) return "B";
    else if (p >= 50) return "C";
    else return "D";
}

/* ---------------------- File handling ---------------------- */

void load_students(void) {
    FILE *fp = fopen(DATA_FILE, "r");
    Student s;

    student_count = 0;
    if (fp == NULL) return;                 /* no file yet = no students */

    while (student_count < MAX_STUDENTS &&
           fscanf(fp, "%d|%49[^|]|%d|%d|%d|%d|%d\n",
                  &s.roll, s.name,
                  &s.marks[0], &s.marks[1], &s.marks[2],
                  &s.marks[3], &s.marks[4]) == 7) {
        students[student_count++] = s;
    }
    fclose(fp);
}

void save_students(void) {
    int i;
    FILE *fp = fopen(DATA_FILE, "w");
    if (fp == NULL) return;

    for (i = 0; i < student_count; i++) {
        fprintf(fp, "%d|%s|%d|%d|%d|%d|%d\n",
                students[i].roll, students[i].name,
                students[i].marks[0], students[i].marks[1],
                students[i].marks[2], students[i].marks[3],
                students[i].marks[4]);
    }
    fclose(fp);
}

int find_student(int roll) {
    int i;
    for (i = 0; i < student_count; i++)
        if (students[i].roll == roll)
            return i;
    return -1;
}

/* ---------------------- Small helper functions ---------------------- */

/* Convert %20, + etc. from web form data back to normal text */
void url_decode(char *dst, const char *src, int size) {
    int n = 0;
    while (*src && n < size - 1) {
        if (*src == '+') {
            dst[n++] = ' ';
            src++;
        } else if (*src == '%' && src[1] && src[2]) {
            char hex[3] = { src[1], src[2], 0 };
            dst[n++] = (char) strtol(hex, NULL, 16);
            src += 3;
        } else {
            dst[n++] = *src++;
        }
    }
    dst[n] = '\0';
}

/* Read the value of "key" from a body like  key1=val1&key2=val2 */
int get_value(const char *body, const char *key, char *out, int size) {
    char pattern[64];
    const char *p = body;
    int len;
    char raw[256];

    sprintf(pattern, "%s=", key);
    while ((p = strstr(p, pattern)) != NULL) {
        if (p == body || *(p - 1) == '&') {         /* must be a whole key */
            p += strlen(pattern);
            len = 0;
            while (p[len] && p[len] != '&' && len < 255) len++;
            strncpy(raw, p, len);
            raw[len] = '\0';
            url_decode(out, raw, size);
            return 1;
        }
        p++;
    }
    out[0] = '\0';
    return 0;
}

/* Remove characters that could break our file / JSON, and trim spaces */
void clean_name(char *name) {
    char temp[50];
    int i, n = 0;

    for (i = 0; name[i] && n < 49; i++) {
        unsigned char c = (unsigned char) name[i];
        if (c < 32 || c == '"' || c == '\\' || c == '|')
            continue;
        if (c == ' ' && n == 0)          /* skip leading spaces */
            continue;
        temp[n++] = (char) c;
    }
    while (n > 0 && temp[n - 1] == ' ') n--;   /* remove trailing spaces */
    temp[n] = '\0';
    strcpy(name, temp);
}

/* Check that the text is a whole number */
int is_number(const char *s) {
    int i;
    if (s[0] == '\0') return 0;
    for (i = 0; s[i]; i++)
        if (s[i] < '0' || s[i] > '9')
            return 0;
    return 1;
}

/* ---------------------- Sending responses ---------------------- */

void send_all(sock_t client, const char *data, int len) {
    int sent = 0, n;
    while (sent < len) {
        n = send(client, data + sent, len - sent, 0);
        if (n <= 0) return;
        sent += n;
    }
}

void send_response(sock_t client, const char *status, const char *type,
                   const char *body, int len) {
    char header[300];
    int h = sprintf(header,
        "HTTP/1.1 %s\r\n"
        "Content-Type: %s\r\n"
        "Content-Length: %d\r\n"
        "Cache-Control: no-store\r\n"
        "Connection: close\r\n\r\n",
        status, type, len);
    send_all(client, header, h);
    send_all(client, body, len);
}

void send_json(sock_t client, const char *status, const char *json) {
    send_response(client, status, "application/json", json, (int) strlen(json));
}

/* ---------------------- API handlers ---------------------- */

void api_list(sock_t client) {
    int i, pos = 0;
    char *json = malloc(student_count * 300 + 64);
    if (json == NULL) { send_json(client, "500 Internal Server Error", "[]"); return; }

    pos += sprintf(json + pos, "[");
    for (i = 0; i < student_count; i++) {
        Student *s = &students[i];
        pos += sprintf(json + pos,
            "%s{\"roll\":%d,\"name\":\"%s\",\"marks\":[%d,%d,%d,%d,%d],"
            "\"total\":%d,\"percentage\":%.2f,\"grade\":\"%s\",\"result\":\"%s\"}",
            i ? "," : "",
            s->roll, s->name,
            s->marks[0], s->marks[1], s->marks[2], s->marks[3], s->marks[4],
            total_marks(s), percentage(s), get_grade(s),
            is_pass(s) ? "PASS" : "FAIL");
    }
    pos += sprintf(json + pos, "]");

    send_response(client, "200 OK", "application/json", json, pos);
    free(json);
}

void api_save(sock_t client, const char *body) {
    char value[256], key[8];
    Student s;
    int i, index;

    /* roll number */
    get_value(body, "roll", value, sizeof(value));
    if (!is_number(value) || atoi(value) <= 0) {
        send_json(client, "400 Bad Request",
                  "{\"ok\":false,\"error\":\"Enter a valid roll number\"}");
        return;
    }
    s.roll = atoi(value);

    /* name */
    get_value(body, "name", value, sizeof(value));
    strncpy(s.name, value, 49);
    s.name[49] = '\0';
    clean_name(s.name);
    if (s.name[0] == '\0') {
        send_json(client, "400 Bad Request",
                  "{\"ok\":false,\"error\":\"Enter the student name\"}");
        return;
    }

    /* marks of every subject: m0 ... m4 */
    for (i = 0; i < SUBJECTS; i++) {
        sprintf(key, "m%d", i);
        get_value(body, key, value, sizeof(value));
        if (!is_number(value) || atoi(value) > 100) {
            send_json(client, "400 Bad Request",
                      "{\"ok\":false,\"error\":\"Marks must be between 0 and 100\"}");
            return;
        }
        s.marks[i] = atoi(value);
    }

    /* update if roll already exists, otherwise add new */
    index = find_student(s.roll);
    if (index >= 0) {
        students[index] = s;
    } else {
        if (student_count >= MAX_STUDENTS) {
            send_json(client, "400 Bad Request",
                      "{\"ok\":false,\"error\":\"Student list is full\"}");
            return;
        }
        students[student_count++] = s;
    }
    save_students();
    send_json(client, "200 OK", "{\"ok\":true}");
}

void api_delete(sock_t client, const char *body) {
    char value[64];
    int i, index;

    get_value(body, "roll", value, sizeof(value));
    index = find_student(atoi(value));
    if (index < 0) {
        send_json(client, "404 Not Found",
                  "{\"ok\":false,\"error\":\"Student not found\"}");
        return;
    }
    for (i = index; i < student_count - 1; i++)     /* shift the rest up */
        students[i] = students[i + 1];
    student_count--;
    save_students();
    send_json(client, "200 OK", "{\"ok\":true}");
}

/* ---------------------- Serving the web page files ---------------------- */

const char *content_type(const char *path) {
    if (strstr(path, ".html")) return "text/html; charset=utf-8";
    if (strstr(path, ".css"))  return "text/css; charset=utf-8";
    if (strstr(path, ".js"))   return "application/javascript; charset=utf-8";
    if (strstr(path, ".svg"))  return "image/svg+xml";
    if (strstr(path, ".png"))  return "image/png";
    return "application/octet-stream";
}

void serve_file(sock_t client, char *path) {
    char filename[300];
    char *q, *data;
    long size;
    FILE *fp;

    q = strchr(path, '?');                  /* remove ?query part */
    if (q) *q = '\0';
    if (strcmp(path, "/") == 0) strcpy(path, "/index.html");

    if (strstr(path, "..") || strlen(path) > 200) {     /* safety */
        send_response(client, "403 Forbidden", "text/plain", "Forbidden", 9);
        return;
    }

    sprintf(filename, "public%s", path);
    fp = fopen(filename, "rb");
    if (fp == NULL) {
        send_response(client, "404 Not Found", "text/plain", "404 Not Found", 13);
        return;
    }

    fseek(fp, 0, SEEK_END);
    size = ftell(fp);
    fseek(fp, 0, SEEK_SET);
    data = malloc(size + 1);
    if (data == NULL) { fclose(fp); return; }
    size = (long) fread(data, 1, size, fp);
    fclose(fp);

    send_response(client, "200 OK", content_type(path), data, (int) size);
    free(data);
}

/* ---------------------- Handling one request ---------------------- */

void handle_client(sock_t client) {
    char req[BUF_SIZE];
    char method[8], path[256];
    int total = 0, n, header_end = -1, content_len = 0;
    char *body, *cl;

    /* read the request (headers first, then the body if there is one) */
    while (total < BUF_SIZE - 1) {
        n = recv(client, req + total, BUF_SIZE - 1 - total, 0);
        if (n <= 0) break;
        total += n;
        req[total] = '\0';

        if (header_end < 0) {
            char *e = strstr(req, "\r\n\r\n");
            if (e) {
                header_end = (int) (e - req) + 4;
                cl = strstr(req, "ontent-length:");   /* works for any letter case */
                if (cl) content_len = atoi(cl + 14);
            }
        }
        if (header_end >= 0 && total >= header_end + content_len)
            break;
    }
    if (header_end < 0) return;

    sscanf(req, "%7s %255s", method, path);
    body = req + header_end;

    if (strcmp(method, "GET") == 0 && strcmp(path, "/api/students") == 0)
        api_list(client);
    else if (strcmp(method, "POST") == 0 && strcmp(path, "/api/save") == 0)
        api_save(client, body);
    else if (strcmp(method, "POST") == 0 && strcmp(path, "/api/delete") == 0)
        api_delete(client, body);
    else if (strcmp(method, "GET") == 0)
        serve_file(client, path);
    else
        send_response(client, "405 Method Not Allowed", "text/plain", "Not allowed", 11);
}

/* ---------------------- main ---------------------- */

int main(void) {
    sock_t server, client;
    struct sockaddr_in addr;
    int opt = 1;

#ifdef _WIN32
    WSADATA wsa;
    WSAStartup(MAKEWORD(2, 2), &wsa);
#endif

    load_students();

    server = socket(AF_INET, SOCK_STREAM, 0);
    setsockopt(server, SOL_SOCKET, SO_REUSEADDR, (const char *) &opt, sizeof(opt));

    memset(&addr, 0, sizeof(addr));
    addr.sin_family      = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);     /* only this computer */
    addr.sin_port        = htons(PORT);

    if (bind(server, (struct sockaddr *) &addr, sizeof(addr)) < 0) {
        printf("Could not start server. Port %d may already be in use.\n", PORT);
        return 1;
    }
    listen(server, 10);

    printf("=============================================\n");
    printf("  Student Grading System is running!\n");
    printf("  Open this in your browser:\n");
    printf("  http://localhost:%d\n", PORT);
    printf("  (Press Ctrl+C to stop the server)\n");
    printf("=============================================\n");

    while (1) {
        client = accept(server, NULL, NULL);
        if (client < 0) continue;
        handle_client(client);
        CLOSE_SOCKET(client);
    }
    return 0;
}
