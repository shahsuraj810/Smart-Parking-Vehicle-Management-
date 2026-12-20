/*
 * Smart Parking and Vehicle Management System
 * C HTTP backend + HTML/CSS/JavaScript frontend.
 * Storage: CSV files in ./data (no database server required).
 *
 * Build on Windows (MinGW):
 *   gcc src/server.c -o smart_parking.exe -lws2_32
 * Build on Linux:
 *   gcc src/server.c -o smart_parking
 */
#ifdef _WIN32
  #define _CRT_SECURE_NO_WARNINGS
  #include <winsock2.h>
  #include <ws2tcpip.h>
  #include <windows.h>
  typedef SOCKET socket_t;
  #define CLOSESOCKET closesocket
  #define SLEEP_MS(x) Sleep(x)
#else
  #include <sys/types.h>
  #include <sys/socket.h>
  #include <netinet/in.h>
  #include <arpa/inet.h>
  #include <unistd.h>
  #include <sys/stat.h>
  #include <signal.h>
  #include <pthread.h>
  typedef int socket_t;
  #define INVALID_SOCKET (-1)
  #define SOCKET_ERROR (-1)
  #define CLOSESOCKET close
  #define SLEEP_MS(x) usleep((x)*1000)
#endif

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <ctype.h>
#include <errno.h>

#define PORT 8181
#define MAX_REQUEST 16384
#define MAX_VEHICLES 500
#define SLOT_COUNT 20
#define DATA_DIR "data"
#define VEHICLE_FILE "data/vehicles.csv"
#define SLOT_FILE "data/slots.csv"

typedef struct {
    int id;
    char slot[12];
    char plate[24];
    char type[16];
    char owner[64];
    char phone[24];
    char entry[32];
    char exit_time[32];
    double fee;
    int active;
} Vehicle;

static Vehicle vehicles[MAX_VEHICLES];
static int vehicle_count = 0;
static int slot_used[SLOT_COUNT + 1];
#ifdef _WIN32
static CRITICAL_SECTION data_lock;
#define LOCK() EnterCriticalSection(&data_lock)
#define UNLOCK() LeaveCriticalSection(&data_lock)
#else
static pthread_mutex_t data_lock = PTHREAD_MUTEX_INITIALIZER;
#define LOCK() pthread_mutex_lock(&data_lock)
#define UNLOCK() pthread_mutex_unlock(&data_lock)
#endif

static void ensure_data_dir(void) {
#ifdef _WIN32
    CreateDirectoryA(DATA_DIR, NULL);
#else
    (void)mkdir(DATA_DIR, 0755);
#endif
}

static void now_string(char *out, size_t n) {
    time_t t = time(NULL);
    struct tm *tmv = localtime(&t);
    strftime(out, n, "%Y-%m-%d %H:%M:%S", tmv);
}

static void csv_clean(char *s) {
    for (; *s; ++s) if (*s == ',' || *s == '\n' || *s == '\r') *s = ' ';
}

static void save_data(void) {
    FILE *f = fopen(VEHICLE_FILE, "w");
    if (f) {
        fprintf(f, "id,slot,plate,type,owner,phone,entry,exit_time,fee,active\n");
        for (int i = 0; i < vehicle_count; ++i) {
            Vehicle *v = &vehicles[i];
            fprintf(f, "%d,%s,%s,%s,%s,%s,%s,%s,%.2f,%d\n",
                v->id, v->slot, v->plate, v->type, v->owner, v->phone,
                v->entry, v->exit_time, v->fee, v->active);
        }
        fclose(f);
    }
    f = fopen(SLOT_FILE, "w");
    if (f) {
        fprintf(f, "slot,status\n");
        for (int i = 1; i <= SLOT_COUNT; ++i)
            fprintf(f, "P%02d,%s\n", i, slot_used[i] ? "occupied" : "available");
        fclose(f);
    }
}

static void load_data(void) {
    ensure_data_dir();
    FILE *f = fopen(VEHICLE_FILE, "r");
    if (f) {
        char line[512];
        fgets(line, sizeof(line), f);
        while (fgets(line, sizeof(line), f) && vehicle_count < MAX_VEHICLES) {
            Vehicle v;
            memset(&v, 0, sizeof(v));
            char *p = strtok(line, ","); if (!p) continue; v.id = atoi(p);
            p = strtok(NULL, ","); if (!p) continue; snprintf(v.slot,sizeof(v.slot),"%s",p);
            p = strtok(NULL, ","); if (!p) continue; snprintf(v.plate,sizeof(v.plate),"%s",p);
            p = strtok(NULL, ","); if (!p) continue; snprintf(v.type,sizeof(v.type),"%s",p);
            p = strtok(NULL, ","); if (!p) continue; snprintf(v.owner,sizeof(v.owner),"%s",p);
            p = strtok(NULL, ","); if (!p) continue; snprintf(v.phone,sizeof(v.phone),"%s",p);
            p = strtok(NULL, ","); if (!p) continue; snprintf(v.entry,sizeof(v.entry),"%s",p);
            p = strtok(NULL, ","); if (!p) continue; snprintf(v.exit_time,sizeof(v.exit_time),"%s",p);
            p = strtok(NULL, ","); if (!p) continue; v.fee = atof(p);
            p = strtok(NULL, ","); if (!p) continue; v.active = atoi(p);
            vehicles[vehicle_count++] = v;
        }
        fclose(f);
    }
    memset(slot_used, 0, sizeof(slot_used));
    for (int i = 0; i < vehicle_count; ++i) {
        if (vehicles[i].active) {
            int n = atoi(vehicles[i].slot + 1);
            if (n >= 1 && n <= SLOT_COUNT) slot_used[n] = 1;
        }
    }
    save_data();
}

static void send_response(socket_t client, int status, const char *type, const char *body) {
    char header[512];
    const char *reason = status == 200 ? "OK" : status == 400 ? "Bad Request" :
                         status == 404 ? "Not Found" : status == 409 ? "Conflict" : "500 Internal Server Error";
    int len = (int)strlen(body);
    snprintf(header, sizeof(header),
        "HTTP/1.1 %d %s\r\nContent-Type: %s; charset=utf-8\r\n"
        "Content-Length: %d\r\nAccess-Control-Allow-Origin: *\r\n"
        "Access-Control-Allow-Methods: GET, POST, OPTIONS\r\n"
        "Access-Control-Allow-Headers: Content-Type\r\nConnection: close\r\n\r\n",
        status, reason, type, len);
    send(client, header, (int)strlen(header), 0);
    send(client, body, len, 0);
}

static void json_error(socket_t c, int status, const char *msg) {
    char b[512];
    snprintf(b, sizeof(b), "{\"ok\":false,\"message\":\"%s\"}", msg);
    send_response(c, status, "application/json", b);
}

static void get_param(const char *body, const char *key, char *out, size_t outsz) {
    out[0] = '\0';
    char pattern[80];
    snprintf(pattern, sizeof(pattern), "%s=", key);
    const char *p = strstr(body, pattern);
    if (!p) return;
    p += strlen(pattern);
    size_t i = 0;
    while (*p && *p != '&' && i + 1 < outsz) {
        if (*p == '+') out[i++] = ' ';
        else if (*p == '%' && isxdigit((unsigned char)p[1]) && isxdigit((unsigned char)p[2])) {
            char hex[3] = {p[1], p[2], 0};
            out[i++] = (char)strtol(hex, NULL, 16); p += 2;
        } else out[i++] = *p;
        ++p;
    }
    out[i] = '\0';
}

static int find_active_plate(const char *plate) {
    for (int i = 0; i < vehicle_count; ++i)
        if (vehicles[i].active && strcmp(vehicles[i].plate, plate) == 0) return i;
    return -1;
}

static void api_slots(socket_t c) {
    char out[4096];
    int used = 0;
    strcpy(out, "{\"ok\":true,\"total\":20,\"available\":");
    for (int i = 1; i <= SLOT_COUNT; ++i) if (slot_used[i]) used++;
    char temp[64];
    snprintf(temp, sizeof(temp), "%d,\"occupied\":%d,\"slots\":[", SLOT_COUNT-used, used);
    strcat(out, temp);
    for (int i = 1; i <= SLOT_COUNT; ++i) {
        char item[96];
        snprintf(item, sizeof(item), "%s{\"slot\":\"P%02d\",\"status\":\"%s\"}",
            i == 1 ? "" : ",", i, slot_used[i] ? "occupied" : "available");
        strcat(out, item);
    }
    strcat(out, "]}");
    send_response(c, 200, "application/json", out);
}

static void api_vehicles(socket_t c) {
    char out[14000];
    strcpy(out, "{\"ok\":true,\"vehicles\":[");
    int first = 1;
    for (int i = vehicle_count - 1; i >= 0; --i) {
        Vehicle *v = &vehicles[i];
        if (!v->active) continue;
        char item[512];
        snprintf(item, sizeof(item),
            "%s{\"id\":%d,\"slot\":\"%s\",\"plate\":\"%s\",\"type\":\"%s\","
            "\"owner\":\"%s\",\"phone\":\"%s\",\"entry\":\"%s\"}",
            first ? "" : ",", v->id, v->slot, v->plate, v->type, v->owner, v->phone, v->entry);
        strcat(out, item); first = 0;
    }
    strcat(out, "]}");
    send_response(c, 200, "application/json", out);
}

static void api_history(socket_t c) {
    char out[14000];
    strcpy(out, "{\"ok\":true,\"history\":[");
    int first = 1;
    for (int i = vehicle_count - 1; i >= 0; --i) {
        Vehicle *v = &vehicles[i];
        if (v->active) continue;
        char item[640];
        snprintf(item, sizeof(item),
            "%s{\"id\":%d,\"slot\":\"%s\",\"plate\":\"%s\",\"type\":\"%s\","
            "\"owner\":\"%s\",\"entry\":\"%s\",\"exit\":\"%s\",\"fee\":%.2f}",
            first ? "" : ",", v->id, v->slot, v->plate, v->type, v->owner,
            v->entry, v->exit_time, v->fee);
        strcat(out, item); first = 0;
    }
    strcat(out, "]}");
    send_response(c, 200, "application/json", out);
}

static void api_entry(socket_t c, const char *body) {
    char plate[24], type[16], owner[64], phone[24], slot[12];
    get_param(body,"plate",plate,sizeof(plate)); get_param(body,"type",type,sizeof(type));
    get_param(body,"owner",owner,sizeof(owner)); get_param(body,"phone",phone,sizeof(phone));
    if (!phone[0]) snprintf(phone,sizeof(phone),"-");
    get_param(body,"slot",slot,sizeof(slot));
    if (!plate[0] || !type[0] || !owner[0] || !slot[0]) {
        json_error(c,400,"Please provide vehicle number, type, owner and parking slot."); return;
    }
    for (char *p=plate; *p; ++p) *p=(char)toupper((unsigned char)*p);
    csv_clean(plate); csv_clean(type); csv_clean(owner); csv_clean(phone); csv_clean(slot);
    int n = atoi(slot + 1);
    if (n < 1 || n > SLOT_COUNT || slot[0] != 'P') { json_error(c,400,"Invalid parking slot."); return; }
    if (find_active_plate(plate) >= 0) { json_error(c,409,"This vehicle is already parked."); return; }
    if (slot_used[n]) { json_error(c,409,"That parking slot is already occupied."); return; }
    if (vehicle_count >= MAX_VEHICLES) { json_error(c,500,"Storage limit reached."); return; }
    Vehicle *v = &vehicles[vehicle_count++];
    memset(v,0,sizeof(*v)); v->id = vehicle_count;
    snprintf(v->slot,sizeof(v->slot),"%s",slot); snprintf(v->plate,sizeof(v->plate),"%s",plate);
    snprintf(v->type,sizeof(v->type),"%s",type); snprintf(v->owner,sizeof(v->owner),"%s",owner);
    snprintf(v->phone,sizeof(v->phone),"%s",phone); now_string(v->entry,sizeof(v->entry));
    v->active=1; slot_used[n]=1; save_data();
    send_response(c,200,"application/json","{\"ok\":true,\"message\":\"Vehicle entry recorded successfully.\"}");
}

static void api_exit(socket_t c, const char *body) {
    char plate[24]; get_param(body,"plate",plate,sizeof(plate));
    for (char *p=plate; *p; ++p) *p=(char)toupper((unsigned char)*p);
    int i=find_active_plate(plate);
    if (i<0) { json_error(c,404,"Active vehicle not found."); return; }
    Vehicle *v=&vehicles[i]; now_string(v->exit_time,sizeof(v->exit_time));
    /* Demo billing: minimum one hour; rates are illustrative and configurable in this function. */
    time_t now=time(NULL);
    struct tm tm_entry;
    memset(&tm_entry,0,sizeof(tm_entry));
    sscanf(v->entry,"%d-%d-%d %d:%d:%d",&tm_entry.tm_year,&tm_entry.tm_mon,&tm_entry.tm_mday,
           &tm_entry.tm_hour,&tm_entry.tm_min,&tm_entry.tm_sec);
    tm_entry.tm_year-=1900; tm_entry.tm_mon-=1;
    time_t entered=mktime(&tm_entry);
    double hours=difftime(now,entered)/3600.0;
    if (hours<1.0) hours=1.0;
    double rate=strcmp(v->type,"Car")==0 ? 30.0 : strcmp(v->type,"Bike")==0 ? 10.0 : 50.0;
    v->fee=(double)((int)(hours+0.999999))*rate;
    v->active=0; int n=atoi(v->slot+1); if(n>=1&&n<=SLOT_COUNT) slot_used[n]=0;
    save_data();
    char response[256];
    snprintf(response,sizeof(response),"{\"ok\":true,\"message\":\"Vehicle exit recorded.\",\"fee\":%.2f,\"slot\":\"%s\"}",v->fee,v->slot);
    send_response(c,200,"application/json",response);
}

static void serve_file(socket_t c, const char *path) {
    char full[256];
    if (strcmp(path,"/")==0) snprintf(full,sizeof(full),"web/index.html");
    else if (strncmp(path,"/assets/",8)==0) snprintf(full,sizeof(full),"web%s",path);
    else { send_response(c,404,"text/plain","Not found"); return; }
    FILE *f=fopen(full,"rb");
    if(!f){ send_response(c,404,"text/plain","File not found"); return; }
    fseek(f,0,SEEK_END); long size=ftell(f); rewind(f);
    char *buf=(char*)malloc((size_t)size+1);
    if(!buf){ fclose(f); json_error(c,500,"Out of memory"); return; }
    fread(buf,1,(size_t)size,f); fclose(f); buf[size]=0;
    const char *type=strstr(full,".css")?"text/css":strstr(full,".js")?"application/javascript":"text/html";
    send_response(c,200,type,buf); free(buf);
}

static void handle_client(socket_t c) {
    char req[MAX_REQUEST]; int received=0;
    while(received<MAX_REQUEST-1) {
        int n=recv(c,req+received,MAX_REQUEST-1-received,0);
        if(n<=0) break;
        received+=n; req[received]=0;
        if(strstr(req,"\r\n\r\n")) {
            char *cl=strstr(req,"Content-Length:");
            int expected=0;
            if(cl) expected=atoi(cl+15);
            char *body=strstr(req,"\r\n\r\n")+4;
            int have=received-(int)(body-req);
            if(have>=expected) break;
        }
    }
    req[received]=0;
    char method[8]="", path[256]="";
    sscanf(req,"%7s %255s",method,path);
    char *body=strstr(req,"\r\n\r\n"); body=body?body+4:"";
    if(strcmp(method,"OPTIONS")==0) { send_response(c,200,"text/plain",""); }
    else if(strcmp(method,"GET")==0 && strcmp(path,"/api/slots")==0) { LOCK(); api_slots(c); UNLOCK(); }
    else if(strcmp(method,"GET")==0 && strcmp(path,"/api/vehicles")==0) { LOCK(); api_vehicles(c); UNLOCK(); }
    else if(strcmp(method,"GET")==0 && strcmp(path,"/api/history")==0) { LOCK(); api_history(c); UNLOCK(); }
    else if(strcmp(method,"POST")==0 && strcmp(path,"/api/entry")==0) { LOCK(); api_entry(c,body); UNLOCK(); }
    else if(strcmp(method,"POST")==0 && strcmp(path,"/api/exit")==0) { LOCK(); api_exit(c,body); UNLOCK(); }
    else if(strcmp(method,"GET")==0) serve_file(c,path);
    else json_error(c,404,"Endpoint not found.");
    CLOSESOCKET(c);
}

int main(void) {
#ifdef _WIN32
    WSADATA wsa; WSAStartup(MAKEWORD(2,2),&wsa);
    InitializeCriticalSection(&data_lock);
#else
    signal(SIGPIPE,SIG_IGN);
#endif
    load_data();
    socket_t server=socket(AF_INET,SOCK_STREAM,0);
    if(server==INVALID_SOCKET){ fprintf(stderr,"Could not create socket.\n"); return 1; }
    int opt=1; setsockopt(server,SOL_SOCKET,SO_REUSEADDR,(const char*)&opt,sizeof(opt));
    struct sockaddr_in addr; memset(&addr,0,sizeof(addr));
    addr.sin_family=AF_INET; addr.sin_addr.s_addr=INADDR_ANY; addr.sin_port=htons(PORT);
    if(bind(server,(struct sockaddr*)&addr,sizeof(addr))==SOCKET_ERROR || listen(server,10)==SOCKET_ERROR){
        fprintf(stderr,"Could not bind port %d. Is it already in use?\n",PORT); CLOSESOCKET(server); return 1;
    }
    printf("\nSmart Parking and Vehicle Management System\n");
    printf("Open http://localhost:%d in your browser.\n",PORT);
    printf("Press Ctrl+C to stop the server.\n\n");
    while(1){
        socket_t client=accept(server,NULL,NULL);
        if(client==INVALID_SOCKET) continue;
#ifdef _WIN32
        /* Simple single-request server: sufficient for a small classroom demo. */
        handle_client(client);
#else
        /* Keep implementation simple and synchronous for portability. */
        handle_client(client);
#endif
    }
    CLOSESOCKET(server);
#ifdef _WIN32
    WSACleanup(); DeleteCriticalSection(&data_lock);
#endif
    return 0;
}
