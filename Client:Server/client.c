#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <errno.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <sys/types.h>

#define server_Fifo "./serverFifo"      //server fifo directory
#define fifo_name_len 128
#define max_clients 128
#define max_parameters 256  

//send request to server struct
typedef struct {
    pid_t pid;
    int sysCallNum;
    int numParameters;
    int parameterSize;
    char parameters[max_parameters];
} Request;

//servers reply struct
typedef struct {
    pid_t pid;      
    int sizeOfResult;
    char result[512];
} Reply;


static void strip_newline(char *s) {
    size_t l = strlen(s);
    if (l > 0 && s[l - 1] == '\n') s[l - 1] = '\0';
}

int main(void) {
    pid_t pid = getpid();   //getting pid from recent client
    char clientFifo[fifo_name_len];
    snprintf(clientFifo, sizeof(clientFifo), "./client_%d_fifo", pid);

    //make client fifo
    if (mkfifo(clientFifo, 0666) == -1 && errno != EEXIST) {
        perror("mkfifo(client fifo)");
        exit(EXIT_FAILURE);
    }

    //open server fifo so it can write only
    int serverFd = open(server_Fifo, O_WRONLY);
    if (serverFd == -1) {
        perror("open(serverFifo)");
        unlink(clientFifo); 
        exit(EXIT_FAILURE);
    }

    
    Request request = {0};
    request.pid = pid;
    request.sysCallNum = 1;
    request.numParameters = 1;
    
    strncpy(request.parameters, clientFifo, max_parameters - 1);
    request.parameterSize = strlen(request.parameters) + 1;
    //request sent to server to connect
    if (write(serverFd, &request, sizeof(request)) == -1) {
        perror("write Connect");
        close(serverFd);
        unlink(clientFifo);
        exit(EXIT_FAILURE);
    }

    //open client fifo to read only
    int clientFd = open(clientFifo, O_RDONLY);
    if (clientFd == -1) {
        perror("open(clientFifo) for read");
        close(serverFd);
        unlink(clientFifo);
        exit(EXIT_FAILURE);
    }

    
    Reply connectReply;
    ssize_t rr = read(clientFd, &connectReply, sizeof(connectReply));
    if (rr > 0) {
        printf("Server says: %s\n", connectReply.result);
    } else {
        printf("No response from server after connect.\n");
        
    }

    printf("Client (pid=%d) is connected. Client FIFO: %s\n", pid, clientFifo);

    //system call 1
    while (1) {
        printf("\nChoose an action:\n");
        printf("2 - Number\n");
        printf("3 - Text\n");
        printf("4 - Store\n");
        printf("5 - Recall\n");
        printf("0 - EXIT\n");
        printf("-1 - SHUTDOWN\n");
        printf("Enter system call number: ");

        int sc = 0;
        if (scanf("%d", &sc) != 1) {
            int c; while ((c = getchar()) != '\n' && c != EOF); 
            continue;
        }
        getchar();

        
        memset(&request, 0, sizeof(request));
        request.pid = pid;
        request.sysCallNum = sc;

        if (sc == 0 || sc == -1) {
           
            request.numParameters = 0;
            request.parameterSize = 0;
            request.parameters[0] = '\0';

            if (write(serverFd, &request, sizeof(request)) == -1)
                perror("write Exit/Shutdown");

            
            close(clientFd);
            unlink(clientFifo);
            close(serverFd);

            if (sc == 0)
                printf("The client is exiting.\n");
            else
                printf("The client requested server shutdown and exits.\n");

            break;
            //getting parameters for system calls 2-4
        } else if (sc >= 2 && sc <= 4) {
           

            int n = 0;
            printf("How many parameters (1..10)?: ");
            if (scanf("%d", &n) != 1 || n <= 0) {
                int c; while ((c = getchar()) != '\n' && c != EOF);
                printf("Invalid number of parameters.\n");
                continue;
            }
            if (n > 10) n = 10; 
            getchar(); 

            request.numParameters = n;

            char buffer[max_parameters] = {0};
            //get parameters
            for (int i = 0; i < n; ++i) {
                char tmp[64];
                printf("Enter the parameter %d: ", i + 1);
                if (!fgets(tmp, sizeof(tmp), stdin)) tmp[0] = '\0';
                strip_newline(tmp);

                if (i > 0)
                    strncat(buffer, "|", sizeof(buffer) - strlen(buffer) - 1);
                strncat(buffer, tmp, sizeof(buffer) - strlen(buffer) - 1);
            }

            strncpy(request.parameters, buffer, max_parameters - 1);
            request.parameterSize = strlen(request.parameters) + 1;
        //system call 5 -recall
        } else if (sc == 5) {
            
            request.numParameters = 0;
            request.parameterSize = 0;
            request.parameters[0] = '\0';

        } else {
            printf("Invalid system call number. Try again.\n");
            continue;
        }

        //request server
        if (write(serverFd, &request, sizeof(request)) == -1) {
            perror("Write the request");
            break;
        }

        //waiting for server to reply
        Reply reply;
        ssize_t r = read(clientFd, &reply, sizeof(reply));
        if (r > 0) {
            printf("Reply from server (pid=%d): %s\n", reply.pid, reply.result);
        } else if (r == 0) {
            printf("Server closed client FIFO or sent no data.\n");
          
            break;
        } else {
            perror("read reply");
            break;
        }
    }

    return 0;
}
