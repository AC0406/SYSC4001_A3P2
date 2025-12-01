/**
 * SYSC4001 Assignment 3 - Part 2.a
 * Concurrent TAs marking exams - UNSYNCHRONIZED VERSION
 * Alvan Chaudhury
 *
 * This program creates n TA processes that mark exams concurrently.
 * Race conditions are expected and allowed for this part.
 * Shared memory contains current exam and rubric.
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
#include <dirent.h>
#include <cctype>

// Shared memory structures
#define MAX_EXAM_NAME 20
#define MAX_STUDENT_NUM 5
#define MAX_RUBRIC_LINES 6
#define MAX_QUESTIONS 5

typedef struct {
    char current_exam[MAX_EXAM_NAME];          // Current exam filename
    char student_num[MAX_STUDENT_NUM];         // Student number from exam
    int  exam_marked_questions[MAX_QUESTIONS]; // 0=unmarked, 1=marked
    int  current_question_index;               // Next question to mark (0-4)
    int  exam_complete;                        // 0=not complete, 1=complete
} SharedExam;

typedef struct {
    char rubric_lines[MAX_RUBRIC_LINES][50];   // 5 rubric lines + null
    int  num_lines;
} SharedRubric;

typedef struct {
    SharedExam   exam;
    SharedRubric rubric;
    int          next_exam_ready;              // Flag for next exam loading
} SharedData;

// Global shared memory pointer
SharedData *shared_data = NULL;

// Function prototypes
void load_rubric();
void load_exam(int exam_num);
void review_rubric(int ta_id);
void mark_questions(int ta_id);
int  get_next_exam_number();
void cleanup_shared_memory();

int main(int argc, char *argv[]) {
    if (argc != 2) {
        printf("Usage: %s <number_of_TAs>\n", argv[0]);
        return 1;
    }

    int num_tas = atoi(argv[1]);
    if (num_tas < 2) {
        printf("Need at least 2 TAs\n");
        return 1;
    }

    srand(time(NULL));

    // Create shared memory
    int shm_fd = shm_open("/ta_exam_shm", O_CREAT | O_RDWR, 0666);
    if (shm_fd == -1) {
        perror("shm_open failed");
        return 1;
    }

    if (ftruncate(shm_fd, sizeof(SharedData)) == -1) {
        perror("ftruncate failed");
        return 1;
    }

    shared_data = (SharedData*) mmap(0, sizeof(SharedData),
                                     PROT_READ | PROT_WRITE,
                                     MAP_SHARED, shm_fd, 0);
    if (shared_data == MAP_FAILED) {
        perror("mmap failed");
        exit(1);
    }

    // Initialize shared data
    memset(shared_data, 0, sizeof(SharedData));
    shared_data->exam.current_question_index = 0;
    shared_data->rubric.num_lines = 0;

    printf("TA Marking Simulator starting with %d TAs...\n", num_tas);
    printf("Shared memory initialized at %p\n", (void*)shared_data);

    // Load initial rubric and first exam (parent process)
    load_rubric();
    load_exam(1);

    // Create TA processes
    pid_t *tas = (pid_t*) malloc(sizeof(pid_t) * num_tas);
    if (!tas) {
        perror("malloc");
        cleanup_shared_memory();
        return 1;
    }

    for (int i = 0; i < num_tas; i++) {
        tas[i] = fork();
        if (tas[i] == 0) {
            // Child - TA process
            int ta_id = i + 1;
            printf("TA #%d (PID %d) started\n", ta_id, getpid());

            while (1) {
                // Wait a bit before checking shared exam
                usleep(random() % 500000 + 500000); // 0.5-1.0 sec

                if (shared_data->exam.exam_complete) {
                    // Check if we should load next exam
                    if (shared_data->next_exam_ready &&
                        get_next_exam_number() <= 9999) {

                        int next_exam = get_next_exam_number();
                        printf("TA #%d loading exam %04d\n", ta_id, next_exam);
                        load_exam(next_exam);
                        shared_data->next_exam_ready = 0;
                    }
                } else {
                    // Work on current exam
                    review_rubric(ta_id);
                    mark_questions(ta_id);
                }

                // Check for termination condition
                if (strcmp(shared_data->exam.student_num, "9999") == 0) {
                    printf("TA #%d detected student 9999 - terminating\n", ta_id);
                    break;
                }
            }
            exit(0);
        } else if (tas[i] < 0) {
            perror("fork");
        }
    }

    // Parent waits for all TAs to finish
    for (int i = 0; i < num_tas; i++) {
        wait(NULL);
    }

    free(tas);

    printf("All TAs finished. Cleaning up...\n");
    cleanup_shared_memory();
    return 0;
}

void load_rubric() {
    FILE *rubric_file = fopen("rubric.txt", "r");
    if (!rubric_file) {
        perror("Failed to open rubric.txt");
        exit(1);
    }

    printf("Loading rubric into shared memory...\n");
    shared_data->rubric.num_lines = 0;
    char line[50];

    while (fgets(line, sizeof(line), rubric_file) &&
           shared_data->rubric.num_lines < 5) {

        line[strcspn(line, "\n")] = 0; // Remove newline
        strcpy(shared_data->rubric.rubric_lines[shared_data->rubric.num_lines],
               line);
        shared_data->rubric.num_lines++;
    }
    fclose(rubric_file);

    printf("Rubric loaded (%d lines):\n", shared_data->rubric.num_lines);
    for (int i = 0; i < shared_data->rubric.num_lines; i++) {
        printf("  Line %d: %s\n", i + 1, shared_data->rubric.rubric_lines[i]);
    }
}

void load_exam(int exam_num) {
    char filename[20];
    sprintf(filename, "%04d.txt", exam_num);

    FILE *exam_file = fopen(filename, "r");
    if (!exam_file) {
        printf("Exam file %s not found - stopping\n", filename);
        shared_data->exam.exam_complete = 1;
        strcpy(shared_data->exam.student_num, "9999");
        return;
    }

    printf("Loading exam %s into shared memory...\n", filename);

    // Read first line (student number)
    char student_line[100];
    if (fgets(student_line, sizeof(student_line), exam_file)) {
        student_line[strcspn(student_line, "\n")] = 0;
        strncpy(shared_data->exam.student_num,
                student_line, MAX_STUDENT_NUM - 1);
        shared_data->exam.student_num[MAX_STUDENT_NUM - 1] = '\0';
    }

    // Reset exam state
    memset(shared_data->exam.exam_marked_questions, 0,
           sizeof(shared_data->exam.exam_marked_questions));
    shared_data->exam.current_question_index = 0;
    shared_data->exam.exam_complete = 0;

    fclose(exam_file);
    printf("Exam %s loaded, student %s\n",
           filename, shared_data->exam.student_num);
    strcpy(shared_data->exam.current_exam, filename);
}

void review_rubric(int ta_id) {
    printf("TA #%d: Reviewing rubric...\n", ta_id);

    // Simulate 0.5-1.0 second review time
    usleep(500000 + (random() % 500000));

    // Check each of 5 rubric lines
    for (int q = 0; q < shared_data->rubric.num_lines; q++) {
        // Randomly decide if needs correction (20% chance)
        if (random() % 5 == 0) {
            printf("TA #%d: Correcting rubric line %d: %s\n",
                   ta_id, q + 1, shared_data->rubric.rubric_lines[q]);

            // Find comma and increment char after it
            char *comma = strchr(shared_data->rubric.rubric_lines[q], ',');
            if (comma && comma[1]) {
                comma[1]++;
            }

            // Write back to file (race condition here!)
            FILE *rubric_file = fopen("rubric.txt", "w");
            if (rubric_file) {
                for (int i = 0; i < shared_data->rubric.num_lines; i++) {
                    fprintf(rubric_file, "%s\n",
                            shared_data->rubric.rubric_lines[i]);
                }
                fclose(rubric_file);
                printf("TA #%d: Rubric updated in file\n", ta_id);
            }
        }
    }
}

void mark_questions(int ta_id) {
    printf("TA #%d: Marking questions for student %s...\n",
           ta_id, shared_data->exam.student_num);

    while (shared_data->exam.current_question_index < MAX_QUESTIONS) {
        int q_index = shared_data->exam.current_question_index;

        // Race condition: multiple TAs might see same unmarked question
        if (shared_data->exam.exam_marked_questions[q_index] == 0) {
            printf("TA #%d marking question %d for student %s\n",
                   ta_id, q_index + 1, shared_data->exam.student_num);

            // Mark 1.0-2.0 seconds
            usleep(1000000 + (random() % 1000000));

            // Mark as done (race condition - should use semaphore in part b)
            shared_data->exam.exam_marked_questions[q_index] = 1;
            shared_data->exam.current_question_index++;

            printf("TA #%d finished question %d for student %s\n",
                   ta_id, q_index + 1, shared_data->exam.student_num);
        } else {
            // Question already marked, try next one
            shared_data->exam.current_question_index++;
        }
    }

    if (shared_data->exam.current_question_index >= MAX_QUESTIONS) {
        printf("TA #%d: Exam %s complete! Signal next exam\n",
               ta_id, shared_data->exam.current_exam);
        shared_data->exam.exam_complete = 1;
        shared_data->next_exam_ready = 1;
    }
}

int get_next_exam_number() {
    static int next_exam = 1;
    return next_exam++;
}

void cleanup_shared_memory() {
    if (shared_data) {
        munmap(shared_data, sizeof(SharedData));
    }
    shm_unlink("/ta_exam_shm");
}
