# A dispersed fragment needs one center tap for its base colour, three red
# and three blue offsets and an alpha/green contribution at offset zero.
# Choose a reverse sweep. Keep addition order fixed and cover all four
# positions exactly once. The only resident sample is the center.
table schedule {
  first stop cached
  0 4 0
  1 4 1
  0 4 1
  1 4 0
  2 4 1
  0 3 1
}
fn count() = len(schedule)
fn feasible(i) = if 0<=i<count() {
  int(schedule_first[i]==schedule_cached[i] && schedule_stop[i]==4)
} else { 0 }
fn cost(i) = if 0<=i<count() {
  4*(1+3+schedule_stop[i]-schedule_first[i])
} else { 0 }
fn value(i) = if 0<=i<count() { schedule_first[i] } else { 0 }
