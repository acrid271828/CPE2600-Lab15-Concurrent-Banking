/**********************************************
*  Filename: TCP Server.c
*  Description: Basic TCP comms
*  Author: Alex Grant
*  Date: 12/10/2024
*  Note: $ make Server
***********************************************/  
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <netdb.h>
#include <netinet/ip.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <unistd.h>
#include <signal.h>
#include <time.h>
#include <pthread.h>
#include <stdatomic.h>
#include "Server.h"


// define some constants 
#define MAX 256
#define SERVER_HOST "localhost"
#define SERVER_IP "127.0.0.1" //"127.0.0.1" $hostname -I
#define BUFLEN 256
#define SERVER_PORT 1234
#define DATABASE_FILE "database.csv"
#define N_THREADS 4

// char line[BUFLEN];
// char* tokens[MAX_TOKENS];
struct sockaddr_in server_addr, client_addr;
int mysock, csock, r, n;
socklen_t len;

typedef struct {
  int name;
  double balance;
} Account;

typedef enum {
  OPEN,
  IN_USE,
  TERM,
  FINISHED,
} ThreadState;

typedef struct {
  Account* account;
  int csock;
  struct sockaddr_in client_addr;
  _Atomic ThreadState state;
} ThreadInfo;

static Account* accounts;
static pthread_t threads[N_THREADS];
static ThreadInfo thread_infos[N_THREADS];
static int accounts_len;
static FILE* logfile;


void exit_handler(int sig) {
    logprint("Process terminated");
    for(int i = 0; i < N_THREADS; i++){
      switch(atomic_load(&thread_infos[i].state)){
        case IN_USE:
          atomic_store(&thread_infos[i].state, TERM);
          sendto(thread_infos[i].csock, "Server shutdown.",
             MAX, 0, (struct sockaddr *)&(thread_infos[i].client_addr), sizeof(thread_infos[i].client_addr));
          // kicks the thread out of waiting for a recvfrom() response
          shutdown(thread_infos[i].csock, SHUT_RDWR);
          // no break
        case FINISHED:
          pthread_join(threads[i], NULL);
          break;
        default:
          break;
      }
    }
    save_accounts();
    free(accounts);
    exit(0);
}

void* handle_user_session(void* thread_info){
  ThreadInfo* data = (ThreadInfo*) thread_info;
  char line[256] = {0};
  char* tokens[MAX_TOKENS];
  tokens[0] = "not exit";
  // process commands
  while(strcmp(tokens[0], "exit") && atomic_load(&data->state) != TERM){
    n = recvfrom(data->csock, line, MAX, 0, NULL, NULL);
    if (n <= 0)
    {
      if (atomic_load(&data->state) != TERM){
        printf("server client died, thread exits\n");
      }
      break;
    }

    char response[MAX] = {0};

    // response if not overridden
    sprintf(response, "Unrecognized command. Type help for a list of commands");

    tokenize(&tokens, line);

    if (tokens[0] == NULL){
      sprintf(response, "Too few arguments. Type help for a list of commands");
    } else if (!strcmp(tokens[0], "balance")){
      sprintf(response, "Current Balance: $%.2f", data->account->balance);
    } else if (!strcmp(tokens[0], "exit")){
      sprintf(response, "Thank you for using Alex Online Banking!");
    } else if (!strcmp(tokens[0], "help")){
      sprintf(response, "Commands: withdraw <amount>, deposit <amount>, balance, exit");
    } else if (!strcmp(tokens[0], "withdraw")){
      if (tokens[1] == NULL){
          sprintf(response, "Too few arguments. Type help for a list of commands");
      } else {
        double amount = atof(tokens[1]);
        if (amount <= 0){
          sprintf(response, "Please enter a positive amount to withdraw");
        } else {
          if (data->account->balance < amount){
            sprintf(response, "Insufficent funds ($%.2f)", data->account->balance);
          } else {
            data->account->balance -= amount;
            sprintf(response, "Withdrawal of $%.2f successful. New Balance: $%.2f", amount, data->account->balance);
            char buffer[MAX];
            sprintf(buffer, "Acc %d: Withdrawal of $%.2f successful. New Balance: $%.2f",
                data->account->name, amount, data->account->balance);
            logprint(buffer);
          }
        }
      }
    } else if (!strcmp(tokens[0], "deposit")){
      if (tokens[1] == NULL){
          sprintf(response, "Too few arguments. Type help for a list of commands");
      } else {
        double amount = atof(tokens[1]);
        if (amount <= 0){
          sprintf(response, "Please enter a positive amount to deposit");
        } else {
          data->account->balance += amount;
          sprintf(response, "Deposit of $%.2f successful. New Balance: $%.2f", amount, data->account->balance);
          char buffer[MAX];
          sprintf(buffer, "Acc %d: Deposit of $%.2f successful. New Balance: $%.2f",
              data->account->name, amount, data->account->balance);
          logprint(buffer);
        }
      }
    }

    // write back to client
    //n = write(csock, line, MAX);
    if (atomic_load(&data->state) != TERM){
      n = sendto(data->csock, response, MAX, 0, (struct sockaddr *)&(data->client_addr), sizeof(data->client_addr));
    }
  }
  data->account = NULL;
  atomic_store(&data->state, FINISHED);
  close(data->csock);
  return NULL;
}

int main (void)
{
  char line[MAX];
  server_init();

  struct sigaction act;
  act.sa_handler = exit_handler;
  act.sa_flags = 0;
  sigemptyset(&act.sa_mask);
  sigaction(SIGINT, &act, NULL);


  while (1) //Try to accept a client request
  {
    printf("server: accepting new connection ...\n");
    len = sizeof(client_addr);
    csock = accept(mysock, (struct sockaddr *)&client_addr, &len);
    if (csock < 0)
    {
      printf("server accept error \n");
    }
    printf("server accepted a client connection from \n");
    //printf("Client: IP= %s port=%d", inet_ntoa(client_addr.sin_addr.s_addr), ntohs(client_addr.sin_port));
    printf("Client: IP= %s port=%d \n", inet_ntoa(client_addr.sin_addr), ntohs(client_addr.sin_port));

    n = sendto(csock, "Welcome! Please enter your account number"
      , MAX, 0, (struct sockaddr *)&client_addr, sizeof(client_addr));
  
    // log in
    Account* account = NULL;
    int success = 0;
    for(int attempts = 3; attempts > 0 && !success; attempts--){
      //n = read(csock, line, MAX);
      n = recvfrom(csock, line, MAX, 0, NULL, NULL);
      if (n <= 0)
      {
        printf("server client died, server loops\n");
        close(csock);
        break;
      }

      if (!strcmp(line, "exit")){
        attempts = 0;
        break;
      }
      // check if account exists
      for(int i = 0; i < accounts_len; i++){
        if (accounts[i].name == atoi(line)){
          account = accounts + i;
          int avail_acc = 1;
          int avail_thread = -1;
          // check if account is already logged into by another terminal or max threads are running
          for(int j = 0; j < N_THREADS; j++){
            if (thread_infos[j].account != NULL && thread_infos[j].account->name == atoi(line)){
              sendto(csock, "Account already logged into by another device", MAX, 0, (struct sockaddr *)&client_addr, sizeof(client_addr));
              avail_acc = 0;
            } else if (atomic_load(&thread_infos[j].state) == OPEN){
              avail_thread = j;
            } else if (atomic_load(&thread_infos[j].state) == FINISHED){
              avail_thread = j;
              pthread_join(threads[avail_thread], NULL);
            }
          }
          if (avail_acc){
            if (avail_thread == -1){
              sendto(csock, "Servers at max capacity. Please try later", MAX, 0, (struct sockaddr *)&client_addr, sizeof(client_addr));
            } else {
              sendto(csock, "Login succesful!", MAX, 0, (struct sockaddr *)&client_addr, sizeof(client_addr));
              // handoff connection info to a thread
              thread_infos[avail_thread].account = account;
              thread_infos[avail_thread].csock = csock;
              thread_infos[avail_thread].client_addr = client_addr;
              thread_infos[avail_thread].state = IN_USE;
              pthread_create(&(threads[avail_thread]), NULL, handle_user_session, (void*) &(thread_infos[avail_thread]));
              success = 1;
            }
          }          
        }
      }
      if (account == NULL){
        sendto(csock, "That account does not exist. If you would like to open one, please call a representative",
           MAX, 0, (struct sockaddr *)&client_addr, sizeof(client_addr));
      }
    }

    if (!success){
      sendto(csock, "Login failed.",
            MAX, 0, (struct sockaddr *)&client_addr, sizeof(client_addr));
      close(csock); 
    }
  }
}

int server_init()
{
  for(int i = 0; i < N_THREADS; i++){
    thread_infos[i].account = NULL;
    thread_infos[i].csock = -1;
  }
  accounts_len = database_init();
  if (accounts_len < 0){
    printf("Account data load error\n");
    exit(1);
  }
  logfile = fopen("server.log", "a");
  if (logfile == NULL){
    printf("Log file open error\n");
    exit(1);
  }
  printf("create stream socket\n");
  mysock = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
  if (mysock < 0)
  {
    printf("socket call failed\n");
  }
  printf("fill server address with host IP and Port number\n");
  server_addr.sin_family = AF_INET;
  server_addr.sin_addr.s_addr = htonl(INADDR_ANY);
  server_addr.sin_port = htons(SERVER_PORT);
  printf("bind the socket");
  r = bind(mysock, (struct sockaddr*)&server_addr, sizeof(server_addr));
  if (r<0)
  {
    printf("bind failed\n");
  }
  printf("server is listening  ...\n");
  listen(mysock, 5); // queue length of 5
  printf("server init done\n");
  return 0;
}

int database_init(){
    FILE *file = fopen(DATABASE_FILE, "r");
    if (!file) {
        perror("Error opening file");
        return -1;
    }

    // Count rows
    size_t line_count = 0;
    char ch;
    while ((ch = fgetc(file)) != EOF) {
        if (ch == '\n') {
            line_count++;
        }
    }
    if (line_count > 0 || ftell(file) > 0) {
        // Double check if last line didn't end in '\n'
        fseek(file, -1, SEEK_END);
        if (fgetc(file) != '\n') {
            line_count++;
        }
    }

    if (line_count == 0) {
        printf("File is empty.\n");
        fclose(file);
        return -1;
    }

    accounts = malloc(line_count * sizeof(Account));
    if (accounts == NULL) {
        perror("Memory allocation failed for rows");
        fclose(file);
        return -1;
    }

    // read data
    rewind(file);
    
    char buffer[128];

    for (size_t i = 0; i < line_count; i++) {
      fgets(buffer, 128, file);
      accounts[i].name = atoi(buffer);
      accounts[i].balance = atof(buffer + strcspn(buffer,",") + 1);
    }

    fclose(file);

    return line_count;
}

int tokenize(char* (*tokens)[MAX_TOKENS], char* line){
  char* token = strtok(line, " ");
  (*tokens)[0] = token;
  for(int i = 1; i < MAX_TOKENS && token != NULL; i++){
      token = strtok(NULL, " ");
      (*tokens)[i] = token;
  }

  // check for excess input
  if (token != NULL){
      char* remainder = token;
      remainder += strlen(token) + 1;
      if (*remainder != '\0'){
          return -1;
      }
  }
  return 0;
}

int save_accounts(){
   FILE *file = fopen(DATABASE_FILE, "w");
    if (!file) {
        perror("Error opening file");
        return -1;
    }

    for(int i = 0; i < accounts_len; i++){
      fprintf(file, "%d,%.2f\n", accounts[i].name, accounts[i].balance);
    }

    logprint("Account data saved");

    fclose(file);
    fclose(logfile);
    return 0;
}

void logprint(char* message){
  time_t now = time(NULL);
  struct tm* time = localtime(&now);
  char buffer[MAX];
  strftime(buffer, sizeof(buffer), "%a %b %H:%M:%S %Y", time);
  fprintf(logfile, "[%s] %s\n", buffer, message);
}