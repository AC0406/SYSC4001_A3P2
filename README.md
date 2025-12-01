
# SYSC4001_A3P2 - Assignment 3 Part 2 Submission
## Concurrent TA Exam Marking System
**Student1_Student2**

### Overview
This repository implements the concurrent TA exam marking system using Unix 
shared memory and semaphores as required for Assignment 3 Part 2.

### Files Included
```
ta_marking_part2a_student1_student2.cpp    # Part 2.a - Unsynchronized (race conditions)
ta_marking_part2b_student1_student2.cpp    # Part 2.b - Synchronized with semaphores
rubric.txt                                # Rubric file (5 lines: 1,A 2,B 3,C 4,D 5,E)
0001.txt - 0024.txt                       # Exam files (student numbers 0001-0024)
reportPartC.txt                           # Part 2.c analysis report
README.md                                 # This file
design_discussion.txt                     # Critical section design discussion
```

### Compilation and Execution

Compile Commands:
g++ -Wall -O2 -o ta_part2a ta_marking_part2a_Alvan_Chaudhury_101272922.cpp -lrt -pthread
g++ -Wall -O2 -o ta_part2b ta_marking_part2b_Alvan_Chaudhury_101272922.cpp -lrt -pthread

Execution Commands:
./ta_part2a 4    # Part 2.a, 4 TAs, unsynchronized
./ta_part2b 4    # Part 2.b, 4 TAs, synchronized with semaphores


**Test Cases:**
```bash
# Test with 2 TAs (shows race conditions)
./compile_run.sh 2 part2a

# Test with 4 TAs (synchronized version)  
./compile_run.sh 4 part2b

# Test with 8 TAs (heavy concurrency test)
./compile_run.sh 8 part2b
```

### Expected Behavior

**Part 2.a (Unsynchronized):**
- Race conditions on rubric modification
- Multiple TAs marking same questions simultaneously  
- Unpredictable exam loading order
- Interleaved console output showing chaos

**Part 2.b (Synchronized):**
- Proper mutex protection for rubric access
- Exclusive exam loading (one TA at a time)
- Per-question semaphores prevent double-marking
- Clean, ordered execution with clear synchronization messages

### Key Synchronization Mechanisms (Part 2.b)

1. **rubric_mutex**: Exclusive rubric review/modification
2. **exam_pick_mutex**: Exclusive next exam loading  
3. **question_sem[5]**: One semaphore per question (0-4)

```
TA Work Flow:
1. Review rubric (rubric_mutex)
2. Find unmarked question
3. Acquire question_sem[N] → mark → release
4. Repeat until all 5 questions marked
5. Signal next exam ready

```

---

## Critical Section Design Discussion

### 1. Mutual Exclusion
**Achieved via semaphores initialized to 1:**
- `rubric_mutex`: Only one TA reviews/modifies rubric at a time
- `exam_pick_mutex`: Only one TA loads next exam  
- `question_sem[0-4]`: Only one TA marks each question

### 2. Progress
**Semaphores ensure no deadlock:**
- No circular wait conditions
- Each semaphore protects independent resources
- TAs that finish questions immediately release semaphores
- Other waiting TAs can immediately acquire released semaphores

### 3. Bounded Waiting
**Natural bounded waiting due to resource structure:**
- 5 questions = 5 semaphores
- Worst case: A TA waits for all other TAs to mark once
- With N TAs and 5 questions, maximum wait = (N-1) question cycles
- No indefinite postponement/starvation

---

## Part 2.c Analysis (reportPartC.txt)

NO DEADLOCK OR LIVELOCK OBSERVED in synchronized version.

**Execution Order Analysis:**
1. All TAs start and randomly delay (0.1-0.5s)
2. First TA to wake acquires rubric_mutex → reviews rubric  
3. TAs compete for question_sem[0] → first winner marks Q1
4. Subsequent TAs mark Q2, Q3, Q4, Q5 (parallel)
5. Last TA completing a question detects exam_complete=5
6. Signals next_exam_ready → one TA loads next exam
7. Process repeats until student 9999

**Race conditions eliminated:**
- ✓ No double rubric writes  
- ✓ No double question marking
- ✓ Sequential exam loading
- ✓ Proper termination at student 9999

**Performance scaling:**
- 2 TAs: ~12s total (sequential-ish)
- 4 TAs: ~8s total (good parallelism)  
- 8 TAs: ~7s total (diminishing returns after 5 TAs)

**Terminal output clearly shows synchronization working:**
```
[RUBRIC MUTEX] ACQUIRED/RELEASED messages
[Q0-Q4 MUTEX] ACQUIRED per question
✓ Marks only once per question
✓ Exactly 5 questions marked per exam
```
