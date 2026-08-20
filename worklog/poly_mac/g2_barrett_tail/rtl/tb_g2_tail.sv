module tb_g2_tail;
  logic        valid_i;
  logic [63:0] lo_ab_i, qest_i, q_i;
  logic        valid_o;
  logic [63:0] result_o;

  g2_tail dut (.*);

  function automatic [63:0] reference_tail(
    input [63:0] lo_ab, input [63:0] qest, input [63:0] q);
    reg [63:0] r;
    begin
      r = lo_ab - (qest * q);
      if (r >= q) r = r - q;
      if (r >= q) r = r - q;
      reference_tail = r;
    end
  endfunction

  task automatic check_case(
    input [63:0] lo_ab, input [63:0] qest, input [63:0] q);
    reg [63:0] expected;
    begin
      valid_i = 1'b1; lo_ab_i = lo_ab; qest_i = qest; q_i = q;
      #1;
      expected = reference_tail(lo_ab, qest, q);
      if (!valid_o || result_o !== expected) begin
        $display("FAIL lo=%h qest=%h q=%h got=%h expected=%h",
                 lo_ab, qest, q, result_o, expected);
        $fatal(1);
      end
    end
  endtask

  function automatic [63:0] next_value(input [63:0] value);
    next_value = {value[62:0], value[63] ^ value[62] ^ value[60] ^ value[59]};
  endfunction

  reg [63:0] seed;
  integer i;
  initial begin
    valid_i = 1'b0; lo_ab_i = '0; qest_i = '0; q_i = '0;
    #1;
    if (valid_o !== 1'b0 || result_o !== '0) $fatal(1, "invalid-path failure");

    check_case(64'h0003ffffffffffff, 64'd0, 64'h0004000000000001);
    check_case(64'h0003ffffffffffff, 64'd1, 64'h0004000000000001);
    check_case(64'h0004000000000000, 64'd1, 64'h0004000000000001);
    check_case(64'h0007ffffffffffff, 64'd2, 64'h0008000000000003);
    check_case(64'h000fffffffffffff, 64'd3, 64'h0010000000000003);
    check_case(64'h3fffffffffffffff, 64'd7, 64'h4000000000000001);

    seed = 64'h1d872b41c6a9e503;
    for (i = 0; i < 10000; i = i + 1) begin
      seed = next_value(seed);
      check_case(seed, {32'b0, seed[31:0] ^ seed[63:32]},
                 (64'h0004000000000001 + (seed & 64'h0000ffffffffffff)) | 64'd1);
    end
    $display("PASS: G2 tail boundary + 10000 deterministic cases");
    $finish;
  end
endmodule
