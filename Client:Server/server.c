#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <errno.h>

#define server_Fifo "./serverFifo"
#define max_parameters 256
#define max_clients 128
#define fifo_name_len 128

//client request struct
typedef struct {
    pid_t pid;
    int sysCallNum;
    int numParameters;
    int parameterSize;
    char parameters[max_parameters];
} Request;

//server reply struct
typedef struct {
    pid_t pid;
    int sizeOfResult;
    char result[512];
} Reply;

typedef struct {
    pid_t pid;
    int fd;
    char fifoName[fifo_name_len];
} clientInfo;

static clientInfo clients[max_clients];


static int indexOfClient(pid_t pid) {
    for (int i = 0; i < max_clients; ++i) {
        if (clients[i].pid == pid) return i;
    }
    return -1;
}

//adding new clients
static int addClient(pid_t pid, const char *fifoName, int fd) {
    for (int i = 0; i < max_clients; ++i) {
        if (clients[i].pid == 0) {
            clients[i].pid = pid;
            clients[i].fd = fd;
            strncpy(clients[i].fifoName, fifoName, fifo_name_len - 1);
            clients[i].fifoName[fifo_name_len - 1] = '\0';
            return i;
        }
    }
    return -1;
}

//removing client indexes
static void deleteClientIndex(int index) {
    if (index < 0 || index >= max_clients) return;
    if (clients[index].fd > 0) close(clients[index].fd);
    clients[index].pid = 0;
    clients[index].fd = -1;
    clients[index].fifoName[0] = '\0';
}

//cleaning client info
static void cleanClients() {
    for (int i = 0; i < max_clients; ++i) {
        if (clients[i].pid != 0) {
            if (clients[i].fd > 0) close(clients[i].fd);
            clients[i].pid = 0;
            clients[i].fd = -1;
            clients[i].fifoName[0] = '\0';
        }
    }
}

int main(void) {
    int serverFd;       //server fifo file descriptor
    Request request;
    Reply reply;
    int valueStored = 0;


    for (int i = 0; i < max_clients; ++i) {
        clients[i].pid = 0;
        clients[i].fd = -1;
        clients[i].fifoName[0] = '\0';
    }

    //making a fifo
    if (mkfifo(server_Fifo, 0666) == -1 && errno != EEXIST) {
        perror("mkfifo(serverFifo)");
        exit(EXIT_FAILURE);
    }

    printf("Server: starting, creating, opening %s\n", server_Fifo);
    //opening the server fifo which lets you read and write
    serverFd = open(server_Fifo, O_RDWR);
    
    if (serverFd == -1) {
        perror("open(serverFifo)");
        unlink(server_Fifo);
        exit(EXIT_FAILURE);
    }

    printf("Server: Ready to take requests.\n");
    //processing client requests
    while (1) {
        ssize_t r = read(serverFd, &request, sizeof(Request));
        if (r == -1) {
            if (errno == EINTR) continue; 
            perror("read(serverFifo)");
            break;
        } else if (r == 0) {
            
            continue;
        } else if (r < (ssize_t)sizeof(Request)) {
            fprintf(stderr, "Server: partial read (%zd bytes)\n", r);
            continue;
        }
        //priting the request information
        printf("\n--- System Call Received ---\n");
        printf("Client pid: %d\n", request.pid);
        printf("System Call Requested: %d with %d parameter(s)\n", request.sysCallNum, request.numParameters);

       
        char parameterCopy[max_parameters];
        size_t len = (size_t)request.parameterSize;
        if (len >= max_parameters) len = max_parameters - 1;
        if (len > 0) {
            memcpy(parameterCopy, request.parameters, len);
        }
        parameterCopy[len] = '\0';

        //if there are parameter, split using a "|"
        if (request.numParameters > 0 && strlen(parameterCopy) > 0) {
            char *saveptr = NULL;
            char *token = strtok_r(parameterCopy, "|", &saveptr);
            int p = 1;
            while (token && p <= request.numParameters) {
                printf("Parameter%d = %s\n", p, token);
                token = strtok_r(NULL, "|", &saveptr);
                ++p;
            }
        } else {
            printf("No parameters.\n");
        }

        memset(&reply, 0, sizeof(Reply));
        reply.pid = request.pid;

        
        if (request.sysCallNum == 1) {
            //the first request sent by a new client (“connect system call”)
            char clientFifo[fifo_name_len];
            strncpy(clientFifo, request.parameters, fifo_name_len - 1);
            clientFifo[fifo_name_len - 1] = '\0';

            printf("Connect request: client fifo = %s\n", clientFifo);

            int clientFd = open(clientFifo, O_WRONLY);
            if (clientFd == -1) {
                perror("open(clientFifo) in CONNECT");
                
                snprintf(reply.result, sizeof(reply.result), "Connection Failed");
            } else {
                int addIdx = addClient(request.pid, clientFifo, clientFd);
                if (addIdx == -1) {
                    fprintf(stderr, "Server: client table is full. Client rejected %d\n", request.pid);
                    close(clientFd);
                    snprintf(reply.result, sizeof(reply.result), "Connection Rejected");
                } else {
                    snprintf(reply.result, sizeof(reply.result), "Connection Successful");
                    printf("Server: saved client %d -> %s (fd=%d)\n", request.pid, clientFifo, clientFd);
                }
            }
            reply.sizeOfResult = strlen(reply.result) + 1;

        } else if (request.sysCallNum == 2) {
            
            snprintf(reply.result, sizeof(reply.result), "%s", request.parameters);
            reply.sizeOfResult = strlen(reply.result) + 1;
            printf("Result = %s\n", reply.result);

        } else if (request.sysCallNum == 3) {
            //text command; tells parameters
            snprintf(reply.result, sizeof(reply.result), "%s", request.parameters);
            reply.sizeOfResult = strlen(reply.result) + 1;
            printf("Result = %s\n", reply.result);

        } else if (request.sysCallNum == 4) {
            //store a value command
            int value = atoi(request.parameters);
            valueStored = value;
            snprintf(reply.result, sizeof(reply.result), "%d", valueStored);
            reply.sizeOfResult = strlen(reply.result) + 1;
            printf("Value stored = %d\n", valueStored);

        } else if (request.sysCallNum == 5) {
            //recall command
            snprintf(reply.result, sizeof(reply.result), "%d", valueStored);
            reply.sizeOfResult = strlen(reply.result) + 1;
            printf("Value recalled = %d\n", valueStored);

        } else if (request.sysCallNum == 0) {
            
            //exit call
            printf("Client %d requested to EXIT\n", request.pid);
            int index = indexOfClient(request.pid);
            if (index != -1) {
                printf("Closing client FIFO (%s) fd = %d\n", clients[index].fifoName, clients[index].fd);
                deleteClientIndex(index);
            } else {
                printf("Client %d not found in map.\n", request.pid);
            }
            
            continue;

        } else if (request.sysCallNum == -1) {
            // Server shutdown command
            printf("Client %d requested SHUTDOWN\n", request.pid);
            cleanClients();
            close(serverFd);
            unlink(server_Fifo);
            printf("Server: shutdown complete. Now exiting.\n");
            exit(EXIT_SUCCESS);

        } else {
            snprintf(reply.result, sizeof(reply.result), "Unknown System Call");
            reply.sizeOfResult = strlen(reply.result) + 1;
            printf("Syscall unknown: %d\n", request.sysCallNum);
        }

        //find the client to reply to
        int index = indexOfClient(request.pid);
        if (index == -1) {
            fprintf(stderr, "Server: no client mapping for pid %d; Reply can't be sent.\n", request.pid);
            continue;
        }

        int clientFd = clients[index].fd;
        if (clientFd < 0) {
            fprintf(stderr, "Server: client fd for pid %d is invalid.\n", request.pid);
            continue;
        }

        //replying to client fifo
        ssize_t w = write(clientFd, &reply, sizeof(Reply));
        if (w == -1) {
            perror("write(clientFifo)");
            
            //removing the client entry if theres an error
            if (errno == EPIPE || errno == EBADF) {
                fprintf(stderr, "Server: client %d FIFO broken or closed, removing client.\n", request.pid);
                deleteClientIndex(index);
            }
        } else {
            printf("Reply sent to client %d (fd=%d). Result = %s\n", request.pid, clientFd, reply.result);
        }
    }

    //clean before exiting
    cleanClients();
    close(serverFd);
    unlink(server_Fifo);
    return 0;
}

