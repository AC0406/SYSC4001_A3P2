/**
 * SYSC4001 Assignment 3 - Part 2.b
 * Concurrent TAs marking exams - SYNCHRONIZED VERSION WITH SEMAPHORES
 * Alvan Chaudhury
 *
 * This program implements proper synchronization using semaphores:
 * - mutex_rubric: exclusive access to rubric review/modification
 * - mutex_exam_pick: exclusive exam picking and loading
 * - mutex_question: exclusive question marking (5 semaphores, one per question)
 */

#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <time.h>
#include <string.h>
#include <semaphore.h>
#include <errno.h>

#define MAX_EXAM_NAME   20
#define MAX_STUDENT_NUM 5
#define MAX_RUBRIC_LINES 6
#define MAX_QUESTIONS   5

typedef struct {
    char current_exam[MAX_EXAM_NAME];
    char student_num[MAX_STUDENT_NUM];
    int  exam_marked_questions[MAX_QUESTIONS];
    int  current_question_index;
    int  exam_complete;
    pid_t current_tas[MAX_QUESTIONS]; // Which TA is marking which question
} SharedExam;

typedef struct {
    char rubric_lines[MAX_RUBRIC_LINES][50];
    int  num_lines;
} SharedRubric;

typedef struct {
    SharedExam   exam;
    SharedRubric rubric;
    int          next_exam_ready;
    pid_t        tas_pids[20]; // Track TA PIDs
    int          num_tas;
} SharedData;

// Semaphore names
#define SEM_RUBRIC       "/ta_rubric_sem"
#define SEM_EXAM_PICK    "/ta_exam_pick_sem"
#define SEM_QUESTION_BASE "/ta_question_sem_%d"

// Globals
SharedData *shared_data = NULL;
sem_t *sem_rubric      = NULL;
sem_t *sem_exam_pick   = NULL;
sem_t *sem_questions[MAX_QUESTIONS] = { NULL };

// Prototypes
void init_semaphores();
void cleanup_semaphores();
void load_rubric();
void load_exam(int exam_num);
void ta_work(int ta_id);
void review_rubric(int ta_id);
void mark_questions(int ta_id);
void cleanup_shared_memory();

int main(int argc, char *argv[]) {
    if (argc != 2) {
        printf("Usage: %s <number_of_TAs>\n", argv[0]);
        return 1;
    }

    int num_tas = atoi(argv[1]);
    if (num_tas < 2 || num_tas > 20) {
        printf("Need 2-20 TAs\n");
        return 1;
    }

    srand(time(NULL) ^ getpid());

    init_semaphores();

    int shm_fd = shm_open("/ta_exam_shm_sync", O_CREAT | O_RDWR, 0666);
    if (shm_fd == -1) {
        perror("shm_open failed");
        cleanup_semaphores();
        return 1;
    }

    if (ftruncate(shm_fd, sizeof(SharedData)) == -1) {
        perror("ftruncate failed");
        cleanup_semaphores();
        return 1;
    }

    shared_data = (SharedData*) mmap(0, sizeof(SharedData),
                                     PROT_READ | PROT_WRITE,
                                     MAP_SHARED, shm_fd, 0);
    if (shared_data == MAP_FAILED) {
        perror("mmap failed");
        cleanup_semaphores();
        exit(1);
    }

    memset(shared_data, 0, sizeof(SharedData));
    shared_data->exam.current_question_index = 0;
    shared_data->rubric.num_lines = 0;
    shared_data->num_tas = num_tas;

    printf("=== SYNCHRONIZED TA MARKING SIMULATOR (Part 2.b) ===\n");
    printf("Starting with %d TAs using semaphores...\n", num_tas);

    sem_wait(sem_rubric);
    load_rubric();
    sem_post(sem_rubric);

    sem_wait(sem_exam_pick);
    load_exam(1);
    sem_post(sem_exam_pick);

    pid_t *tas = (pid_t*) malloc(sizeof(pid_t) * num_tas);
    if (!tas) {
        perror("malloc");
        cleanup_shared_memory();
        cleanup_semaphores();
        return 1;
    }

    for (int i = 0; i < num_tas; i++) {
        tas[i] = fork();
        if (tas[i] == 0) {
            ta_work(i + 1);
            exit(0);
        } else if (tas[i] > 0) {
            shared_data->tas_pids[i] = tas[i];
        } else {
            perror("fork");
        }
    }

    for (int i = 0; i < num_tas; i++) {
        int status;
        waitpid(tas[i], &status, 0);
    }

    free(tas);

    printf("\nAll TAs completed marking. Cleaning up...\n");
    cleanup_shared_memory();
    cleanup_semaphores();
    return 0;
}

void init_semaphores() {
    printf("Initializing semaphores...\n");

    sem_rubric = sem_open(SEM_RUBRIC, O_CREAT, 0666, 1);
    if (sem_rubric == SEM_FAILED) {
        perror("sem_open rubric");
    }

    sem_exam_pick = sem_open(SEM_EXAM_PICK, O_CREAT, 0666, 1);
    if (sem_exam_pick == SEM_FAILED) {
        perror("sem_open exam_pick");
    }

    for (int i = 0; i < MAX_QUESTIONS; i++) {
        char sem_name[32];
        sprintf(sem_name, SEM_QUESTION_BASE, i);
        sem_questions[i] = sem_open(sem_name, O_CREAT, 0666, 1);
        if (sem_questions[i] == SEM_FAILED) {
            perror("sem_open question");
        }
    }
}

void cleanup_semaphores() {
    printf("Cleaning up semaphores...\n");

    if (sem_rubric) {
        sem_close(sem_rubric);
        sem_unlink(SEM_RUBRIC);
    }

    if (sem_exam_pick) {
        sem_close(sem_exam_pick);
        sem_unlink(SEM_EXAM_PICK);
    }

    for (int i = 0; i < MAX_QUESTIONS; i++) {
        if (sem_questions[i]) {
            char sem_name[32];
            sprintf(sem_name, SEM_QUESTION_BASE, i);
            sem_close(sem_questions[i]);
            sem_unlink(sem_name);
        }
    }
}

void load_rubric() {
    FILE *f = fopen("rubric.txt", "r");
    if (!f) {
        perror("rubric.txt");
        return;
    }

    shared_data->rubric.num_lines = 0;
    char line[50];

    while (fgets(line, sizeof(line), f) &&
           shared_data->rubric.num_lines < 5) {

        line[strcspn(line, "\n")] = 0;
        strcpy(shared_data->rubric.rubric_lines[shared_data->rubric.num_lines],
               line);
        shared_data->rubric.num_lines++;
    }
    fclose(f);

    printf("✓ Rubric loaded (%d lines)\n", shared_data->rubric.num_lines);
}

void load_exam(int exam_num) {
    char filename[20];
    sprintf(filename, "%04d.txt", exam_num);

    FILE *f = fopen(filename, "r");
    if (!f) {
        printf("✗ Exam %s not found - TERMINATING\n", filename);
        strcpy(shared_data->exam.student_num, "9999");
        shared_data->exam.exam_complete = 1;
        return;
    }

    char student_line[100];
    if (fgets(student_line, sizeof(student_line), f)) {
        student_line[strcspn(student_line, "\n")] = 0;
        strncpy(shared_data->exam.student_num,
                student_line, MAX_STUDENT_NUM - 1);
        shared_data->exam.student_num[MAX_STUDENT_NUM - 1] = '\0';
    }
    fclose(f);

    memset(shared_data->exam.exam_marked_questions, 0,
           sizeof(shared_data->exam.exam_marked_questions));
    memset(shared_data->exam.current_tas, 0,
           sizeof(shared_data->exam.current_tas));

    shared_data->exam.current_question_index = 0;
    shared_data->exam.exam_complete = 0;
    strcpy(shared_data->exam.current_exam, filename);

    printf("✓ Loaded exam %s (student %s)\n",
           filename, shared_data->exam.student_num);
}

void ta_work(int ta_id) {
    printf("\n=== TA #%d (PID %d) Starting Work ===\n", ta_id, getpid());

    static int next_exam_num = 2; // exam 1 already loaded

    while (1) {
        usleep(100000 + (random() % 400000)); // 0.1-0.5s

        if (strcmp(shared_data->exam.student_num, "9999") == 0) {
            printf("TA #%d: TERMINATING (student 9999 reached)\n", ta_id);
            break;
        }

        if (shared_data->exam.exam_complete) {
            sem_wait(sem_exam_pick);
            if (shared_data->next_exam_ready) {
                int exam_num = next_exam_num++;
                printf("TA #%d: Loading next exam %04d\n", ta_id, exam_num);
                load_exam(exam_num);
                shared_data->next_exam_ready = 0;
            }
            sem_post(sem_exam_pick);
        } else {
            review_rubric(ta_id);
            mark_questions(ta_id);
        }
    }

    printf("TA #%d: Work complete\n", ta_id);
}

void review_rubric(int ta_id) {
    printf("TA #%d: [RUBRIC MUTEX] Reviewing rubric... ", ta_id);
    sem_wait(sem_rubric);
    printf("ACQUIRED\n");

    usleep(500000 + (random() % 500000)); // 0.5-1.0s

    for (int q = 0; q < shared_data->rubric.num_lines; q++) {
        if (random() % 5 == 0) { // 20% chance
            printf("TA #%d: Modifying rubric line %d: '%s' → ",
                   ta_id, q + 1, shared_data->rubric.rubric_lines[q]);

            char *comma = strchr(shared_data->rubric.rubric_lines[q], ',');
            if (comma && comma[1]) {
                comma[1]++;
                printf("'%s'\n", shared_data->rubric.rubric_lines[q]);
            }
        }
    }

    printf("TA #%d: [RUBRIC MUTEX] Rubric review complete, releasing\n", ta_id);
    sem_post(sem_rubric);
}

void mark_questions(int ta_id) {
    printf("TA #%d: Looking for unmarked questions...\n", ta_id);

    int question = -1;
    for (int q = 0; q < MAX_QUESTIONS; q++) {
        if (shared_data->exam.exam_marked_questions[q] == 0) {
            question = q;
            break;
        }
    }

    if (question == -1) {
        printf("TA #%d: No unmarked questions available\n", ta_id);
        return;
    }

    char sem_name[32];
    sprintf(sem_name, SEM_QUESTION_BASE, question);
    sem_t *sem_q = sem_open(sem_name, 0);

    if (!sem_q) {
        perror("sem_open question in mark_questions");
        return;
    }

    printf("TA #%d: [Q%d MUTEX] Attempting to mark question %d... ",
           ta_id, question, question + 1);

    if (sem_wait(sem_q) == 0) {
        if (shared_data->exam.exam_marked_questions[question] == 0) {
            printf("ACQUIRED\n");
            shared_data->exam.current_tas[question] = getpid();

            printf("TA #%d: Marking question %d for student %s (exam %s)\n",
                   ta_id, question + 1,
                   shared_data->exam.student_num,
                   shared_data->exam.current_exam);

            usleep(1000000 + (random() % 1000000)); // 1-2s

            shared_data->exam.exam_marked_questions[question] = 1;
            shared_data->exam.current_tas[question] = 0;

            printf("TA #%d: ✓ Completed question %d for student %s\n",
                   ta_id, question + 1, shared_data->exam.student_num);

            int complete = 1;
            for (int q = 0; q < MAX_QUESTIONS; q++) {
                if (shared_data->exam.exam_marked_questions[q] == 0) {
                    complete = 0;
                    break;
                }
            }
            if (complete) {
                printf("TA #%d: ✓ EXAM %s COMPLETE! (all %d questions marked)\n",
                       ta_id, shared_data->exam.current_exam, MAX_QUESTIONS);
                shared_data->exam.exam_complete = 1;
                shared_data->next_exam_ready = 1;
            }
        } else {
            printf("FAILED (already taken)\n");
        }

        sem_post(sem_q);
        sem_close(sem_q);
    } else {
        printf("FAILED (sem_wait error: %s)\n", strerror(errno));
    }
}

void cleanup_shared_memory() {
    if (shared_data) {
        munmap(shared_data, sizeof(SharedData));
    }
    shm_unlink("/ta_exam_shm_sync");
}
