--                               POK header
--
-- The following file is a part of the POK project. Any modification should
-- be made according to the POK licence. You CANNOT use this file or a part
-- of a file for your own project.
--
-- For more information on the POK licence, please see our LICENCE FILE
--
-- Please follow the coding guidelines described in doc/CODING_GUIDELINES
--
--                                      Copyright (c) 2007-2026 POK team

-- Copyright (c) 2026 POK team
with System.Machine_Code; use System.Machine_Code;
with System.Storage_Elements; use System.Storage_Elements;

package body Board is
   subtype U32 is Unsigned_32;
   RCC   : constant Integer_Address := 16#4002_1000#;
   Flash : constant Integer_Address := 16#4002_2000#;
   PWR   : constant Integer_Address := 16#4000_7000#;
   GPIOA : constant Integer_Address := 16#4800_0000#;
   GPIOB : constant Integer_Address := 16#4800_0400#;
   GPIOC : constant Integer_Address := 16#4800_0800#;
   TIM   : constant Integer_Address := 16#4000_0000#;
   UART  : constant Integer_Address := 16#4001_3800#;

   function Read (A : Integer_Address) return U32 with Inline_Always;
   function Read (A : Integer_Address) return U32 is
      R : U32 with Import, Address => To_Address (A), Volatile_Full_Access;
   begin
      return R;
   end Read;

   procedure Write (A : Integer_Address; V : U32) with Inline_Always;
   procedure Write (A : Integer_Address; V : U32) is
      R : U32 with Import, Address => To_Address (A), Volatile_Full_Access;
   begin
      R := V;
   end Write;

   procedure Update_Register (A : Integer_Address; Clear, Set : U32) is
   begin
      Write (A, (Read (A) and not Clear) or Set);
   end Update_Register;

   function Bit (N : Natural) return U32 is (Shift_Left (1, N))
     with Inline_Always;

   type Pin is record
      Port : Integer_Address;
      Number : Natural;
   end record;
   Rows : constant array (0 .. 7) of Pin :=
     ((GPIOB, 2), (GPIOA, 15), (GPIOA, 2), (GPIOA, 7),
      (GPIOA, 6), (GPIOA, 5), (GPIOB, 0), (GPIOA, 3));
   Reset : constant Pin := (GPIOC, 3);
   Latch : constant Pin := (GPIOC, 4);
   Bank : constant Pin := (GPIOC, 5);
   Clock : constant Pin := (GPIOB, 1);
   Data_Pin : constant Pin := (GPIOA, 4);

   procedure Drive (P : Pin; High : Boolean) with Inline_Always;
   procedure Drive (P : Pin; High : Boolean) is
   begin
      Write (P.Port + 24, Bit (P.Number + (if High then 0 else 16)));
   end Drive;

   procedure Output (P : Pin; Initial : Boolean) is
      Shift : constant Natural := 2 * P.Number;
   begin
      Drive (P, Initial);
      Update_Register (P.Port + 8, 0, Shift_Left (3, Shift));
      Update_Register (P.Port, Shift_Left (3, Shift), Bit (Shift));
   end Output;

   procedure Clock_Bit with Inline_Always;
   procedure Clock_Bit is
   begin
      Drive (Clock, True);
      Asm (".rept 20" & ASCII.LF & "nop" & ASCII.LF & ".endr",
           Clobber => "memory", Volatile => True);
      Drive (Clock, False);
   end Clock_Bit;

   procedure Send_Byte (Value : Unsigned_8) is
      B : Unsigned_8 := Value;
      High : U32;
   begin
      for I in 1 .. 8 loop
         High := U32 (Shift_Right (B, 7));
         Write (GPIOA + 24, Shift_Left (High, 4) or Shift_Left (High xor 1, 20));
         Clock_Bit;
         B := Shift_Left (B, 1);
      end loop;
   end Send_Byte;

   type Ring_Index is mod 256;
   RX : array (Ring_Index) of Unsigned_16 with Volatile_Components;
   Head, Tail : Ring_Index with Volatile;
   Overflow : Boolean with Volatile;
   Images : array (0 .. 1, 0 .. 191) of Unsigned_8
     with Volatile_Components, Export, Convention => C, External_Name => "images";
   Front : U32 with Atomic, Export, Convention => C, External_Name => "front_index";
   Ready : U32 with Atomic;
   Filled : Natural range 0 .. 192 := 0;

   function Frame_Pending return Unsigned_32 is (Ready);

   Display_State : U32 with Atomic;
   Row : Natural range 0 .. 7 := 0;
   Phase : U32 with Volatile, Export, Convention => C, External_Name => "phase";
   Saver : U32 := 1 with Volatile, Export, Convention => C, External_Name => "saver";
   Link_Active : U32 with Volatile, Export, Convention => C, External_Name => "link_active";
   Reset_Rows : U32 with Volatile, Export, Convention => C,
     External_Name => "reset_rows";

   type Counters is record
      Received, Overrun, Other, Full, Discarded, Peak, Updates, Digest,
        Wire_Digest, Drained, Drain_Digest : U32 := 0;
   end record with Convention => C;
   Stats : Counters with Volatile, Export, Convention => C, External_Name => "uart_stats";

   procedure UART_IRQ is
      Status : constant U32 := Read (UART + 28);
      Has_Byte : constant Boolean := (Status and Bit (5)) /= 0;
      Errors : constant U32 := Status and 15;
      B : Unsigned_16;
      Next : Ring_Index;
   begin
      if not Has_Byte and Errors = 0 then
         return;
      end if;
      B := (if Has_Byte then Unsigned_16 (Read (UART + 36) and 255) else 0);
      if Has_Byte then
         Stats.Received := Stats.Received + 1;
         Stats.Wire_Digest := (Stats.Wire_Digest xor U32 (B)) * 16_777_619;
      end if;
      if (Errors and 8) /= 0 then
         Stats.Overrun := Stats.Overrun + 1;
      end if;
      if (Errors and 7) /= 0 then
         Stats.Other := Stats.Other + 1;
      end if;
      if Errors /= 0 then
         Write (UART + 32, Errors);
      end if;
      Next := Head + 1;
      if Next = Tail then
         Stats.Full := Stats.Full + 1;
         Overflow := True;
      else
         Stats.Peak := U32'Max (Stats.Peak, U32 (Next - Tail));
         RX (Head) := (if Errors /= 0 then 257 else B);
         Head := Next;
      end if;
   end UART_IRQ;

   procedure Receive (Buffer : System.Address) is
      Events : array (0 .. 31) of Unsigned_16 with Import, Address => Buffer;
      Mask : U32;
      Count : Natural := 0;
   begin
      if Ready /= 0 then
         Events (0) := 256;
         return;
      end if;
      Asm ("mrs %0, primask" & ASCII.LF & "cpsid i",
           Outputs => U32'Asm_Output ("=r", Mask),
           Clobber => "memory", Volatile => True);
      if Overflow then
         Overflow := False;
         Stats.Discarded := Stats.Discarded + U32 (Head - Tail);
         Tail := Head;
         Events (0) := 257;
         Count := 1;
      end if;
      while Count < 32 and then Tail /= Head loop
         Events (Count) := RX (Tail);
         Tail := Tail + 1;
         Count := Count + 1;
      end loop;
      Asm ("msr primask, %0", Inputs => U32'Asm_Input ("r", Mask),
           Clobber => "memory", Volatile => True);
      for I in 0 .. Count - 1 loop
         Stats.Drained := Stats.Drained + 1;
         Stats.Drain_Digest := (Stats.Drain_Digest xor U32 (Events (I))) * 16_777_619;
      end loop;
      if Count < 32 then
         Events (Count) := 256;
      end if;
   end Receive;

   procedure Display (Update : Unsigned_32) is
      Index : constant U32 := Shift_Right (Update, 8);
   begin
      if Update /= 0 then
         Stats.Updates := Stats.Updates + 1;
         Stats.Digest := (Stats.Digest xor Update) * 16_777_619;
         if Index = 1 then
            Filled := 0;
         elsif Filled = 0 or else Index /= U32 (Filled + 1) then
            Filled := 0;
            return;
         end if;
         Images (Natural (Front xor 1), Filled) := Unsigned_8 (Update and 255);
         Filled := Filled + 1;
         if Filled = 192 then
            Filled := 0;
            Ready := 1;
         end if;
      end if;
   end Display;

   procedure Link (Active, Phase : Unsigned_32) is
   begin
      Display_State := Shift_Left (Phase, 1) or Active;
   end Link;

   procedure Scan_IRQ is
      State : U32;
      Wave, Level : U32;
   begin
      Write (TIM + 16, 0);
      State := Display_State;
      if Reset_Rows /= 0 then
         Reset_Rows := Reset_Rows - 1;
         if Reset_Rows = 0 then
            Drive (Reset, True);
            Drive (Bank, False);
            Drive (Data_Pin, True);
            for I in 1 .. 144 loop
               Clock_Bit;
            end loop;
            Drive (Latch, False);
         end if;
         return;
      end if;

      if Row = 0 then
         if Ready /= 0 then
            Front := Front xor 1;
            Ready := 0;
         end if;
         Saver := (State and 1) xor 1;
         Link_Active := State and 1;
         if Saver /= 0 then
            Phase := Shift_Right (State, 1);
         end if;
      end if;
      Drive (Bank, True);
      Drive (Latch, True);
      for I in reverse 0 .. 23 loop
         if Saver /= 0 then
            Wave := (Phase + U32 (2 * (I / 3) + 2 * Row + 10 * (I mod 3))) and 31;
            Level := (if Wave < 16 then Wave else 31 - Wave);
            Send_Byte (Unsigned_8 (Level * Level));
         else
            Send_Byte (Images (Natural (Front), 24 * Row + I));
         end if;
      end loop;
      for P of Rows loop
         Drive (P, False);
      end loop;
      Asm (".rept 320" & ASCII.LF & "nop" & ASCII.LF & ".endr",
           Clobber => "memory", Volatile => True);
      Drive (Latch, False);
      Drive (Rows (Row), True);
      Row := (Row + 1) mod 8;
   end Scan_IRQ;

   procedure Init (Period_NS : Unsigned_32) is
      Settle : U32 with Volatile;
      TIM_Priority : Unsigned_8 with Import, Volatile,
        Address => To_Address (16#E000_E41C#);
      UART_Priority : Unsigned_8 with Import, Volatile,
        Address => To_Address (16#E000_E425#);
   begin
      Reset_Rows := 1 + 99_999_999 / Period_NS;
      Update_Register (RCC + 16#58#, 0, Bit (28));
      Settle := Read (RCC + 16#58#);
      Update_Register (PWR, Shift_Left (3, 9), Bit (9));
      while (Read (PWR + 16#14#) and Bit (10)) /= 0 loop null; end loop;
      Update_Register (Flash, 7, 4);
      while (Read (Flash) and 7) /= 4 loop null; end loop;
      Update_Register (RCC, 16#F0#, 16#68#);
      while (Read (RCC) and Bit (1)) = 0 loop null; end loop;
      Write (RCC + 12, 1 or Shift_Left (40, 8) or Bit (24));
      Update_Register (RCC, 0, Bit (24));
      while (Read (RCC) and Bit (25)) = 0 loop null; end loop;
      Update_Register (RCC + 8, 3, 3);
      while (Read (RCC + 8) and 12) /= 12 loop null; end loop;

      Update_Register (RCC + 16#4C#, 0, 7);
      Update_Register (RCC + 16#58#, 0, 1);
      Update_Register (RCC + 16#60#, 0, Bit (14));
      Settle := Read (RCC + 16#60#);
      Output (Reset, False);
      Output (Latch, True);
      Output (Bank, True);
      Output (Clock, False);
      Output (Data_Pin, False);
      for P of Rows loop
         Output (P, False);
      end loop;

      -- USART1 RX on PB7, AF7, 38400 baud, 8N1.
      Update_Register (RCC + 16#88#, 3, 0);
      Update_Register (GPIOB + 32, 16#F000_0000#, 16#7000_0000#);
      Update_Register (GPIOB + 12, Shift_Left (3, 14), Bit (14));
      Update_Register (GPIOB, Shift_Left (3, 14), Bit (15));
      Write (UART, 0);
      Write (UART + 4, 0);
      Write (UART + 8, 1);
      Write (UART + 12, (80_000_000 + 19_200) / 38_400);

      Write (TIM + 40, 39);
      Write (TIM + 44, Period_NS / 500 - 1);
      Write (TIM + 20, 1);
      Write (TIM + 16, 0);
      Write (TIM + 12, 1);
      Write (16#E000_ED1C#, 0);
      Write (16#E000_ED20#, 16#1000_0000#);
      TIM_Priority := 16#10#;
      UART_Priority := 0;
      Write (16#E000_E100#, Bit (28));
      Write (16#E000_E104#, Bit (5));
      Write (UART, Bit (5) or Bit (2) or 1);
      Write (TIM, 1);
   end Init;

   -- A failed privileged runtime check must not return to the interrupted code.
   procedure Last_Chance (Location : System.Address; Line : Integer)
     with Export, Convention => C, External_Name => "__gnat_last_chance_handler", No_Return;
   procedure Last_Chance (Location : System.Address; Line : Integer) is
      pragma Unreferenced (Location, Line);
   begin
      loop
         Asm ("wfi", Volatile => True);
      end loop;
   end Last_Chance;
end Board;
