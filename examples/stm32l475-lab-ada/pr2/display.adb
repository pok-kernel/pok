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
with Interfaces; use Interfaces;
with Lab_APEX; use Lab_APEX;
with System;
with System.Machine_Code;

package body Display is
   procedure Idle is
   begin
      System.Machine_Code.Asm ("wfi", Volatile => True);
   end Idle;

   Fault : Code with Volatile;
   procedure Fail (Reason : Code) with No_Return;
   procedure Fail (Reason : Code) is
   begin
      Fault := Reason;
      loop
         Idle;
      end loop;
   end Fail;

   procedure Last_Chance (Location : System.Address; Line : Integer)
     with Export, Convention => C,
          External_Name => "__gnat_last_chance_handler", No_Return;
   procedure Last_Chance (Location : System.Address; Line : Integer) is
      pragma Unreferenced (Location, Line);
   begin
      Fail (Code'Last);
   end Last_Chance;

   procedure Run is
      RX_Name : aliased constant String := "updates_in" & ASCII.NUL;
      TX_Name : aliased constant String := "pixels_out" & ASCII.NUL;
      Link_Name : aliased constant String := "link_in" & ASCII.NUL;
      Wave_Name : aliased constant String := "wave_in" & ASCII.NUL;
      Mode_Name : aliased constant String := "mode_out" & ASCII.NUL;
      RX, TX, Link, Wave, Mode : Port_ID;
      Result, Queue_Result, Validity : Code;
      Size, Sample_Size : Word;
      Updates : aliased array (1 .. 32) of Unsigned_32;
      Sample, Mode_Byte : aliased Unsigned_8;
      Phase : Unsigned_8 := 0;
      Last_Mode : Unsigned_8 := 255;
      Active : Boolean;

      procedure Check_Create is
      begin
         if Result /= OK and Result /= No_Action then
            Fail (Result);
         end if;
      end Check_Create;
   begin
      Create_Queue (RX_Name'Address, 128, 32, Destination, FIFO, RX, Result);
      Check_Create;
      Create_Queue (TX_Name'Address, 128, 1, Source, FIFO, TX, Result);
      Check_Create;
      Create_Sample (Link_Name'Address, 1, Destination, 3_000_000_000, Link, Result);
      Check_Create;
      Create_Sample (Wave_Name'Address, 1, Destination, 250_000_000, Wave, Result);
      Check_Create;
      Create_Sample (Mode_Name'Address, 1, Source, 250_000_000, Mode, Result);
      Check_Create;

      loop
         Receive (RX, 0, Updates'Address, Size, Queue_Result);
         Read_Sample (Link, Sample'Address, Sample_Size, Validity, Result);
         if Result /= OK and Result /= No_Action then
            Fail (Result);
         end if;
         Active := Result = OK and then Validity = Valid and then
           Sample_Size = 1 and then Sample = 1;
         if not Active and then Queue_Result = Not_Available then
            Read_Sample (Wave, Sample'Address, Sample_Size, Validity, Result);
            if Result /= OK and Result /= No_Action then
               Fail (Result);
            end if;
            if Result = OK and then Validity = Valid and then
              Sample_Size = 1 and then Sample <= 31
            then
               Phase := Sample;
            end if;
         end if;

         Mode_Byte := Shift_Left (Phase, 1) or Unsigned_8 (Boolean'Pos (Active));
         if Mode_Byte /= Last_Mode then
            Write_Sample (Mode, Mode_Byte'Address, 1, Result);
            if Result /= OK then
               Fail (Result);
            end if;
            Last_Mode := Mode_Byte;
         end if;

         if Queue_Result = Not_Available then
            Idle;
         elsif Queue_Result /= OK or else Size not in 4 .. 128 or else Size mod 4 /= 0 then
            Fail (Queue_Result);
         else
            declare
               First : Natural := 1;
               Count : constant Natural := Natural (Size / 4);
               Last : Natural;
            begin
               while First <= Count loop
                  Last := First;
                  while Last < Count and then Shift_Right (Updates (Last), 8) /= 192 loop
                     Last := Last + 1;
                  end loop;
                  loop
                     Send (TX, Updates (First)'Address, Word (4 * (Last - First + 1)), 0, Result);
                     exit when Result /= Not_Available;
                     Idle;
                  end loop;
                  if Result /= OK then
                     Fail (Result);
                  end if;
                  First := Last + 1;
               end loop;
            end;
         end if;
      end loop;
   end Run;
end Display;
