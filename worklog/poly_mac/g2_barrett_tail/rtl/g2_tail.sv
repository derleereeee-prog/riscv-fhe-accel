// G2 Barrett tail prototype.
// This module starts after the multiplier and quotient estimate.
// It has no architectural q-state; Ara integration supplies these values.

module g2_tail #(
  parameter int unsigned Width = 64
) (
  input  logic             valid_i,
  input  logic [Width-1:0] lo_ab_i,
  input  logic [Width-1:0] qest_i,
  input  logic [Width-1:0] q_i,
  output logic             valid_o,
  output logic [Width-1:0] result_o
);
  logic [Width-1:0] q_rnd;
  logic [Width-1:0] correction_0;
  logic [Width-1:0] correction_1;

  always_comb begin
    q_rnd        = qest_i * q_i;
    correction_0 = lo_ab_i - q_rnd;
    correction_1 = correction_0;
    if (correction_1 >= q_i) correction_1 = correction_1 - q_i;
    if (correction_1 >= q_i) correction_1 = correction_1 - q_i;
    valid_o  = valid_i;
    result_o = valid_i ? correction_1 : '0;
  end
endmodule
