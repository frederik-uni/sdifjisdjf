from pathlib import Path
root=Path(__file__).resolve().parents[1]
for file in ['NativePhone.cpp','WorldSignals.cpp','WorldSignals.h']:
 s=(root/'src'/file).read_text()
 for term in ['equipmentChoice','requestEquipment','equipmentSnapshot','GetEquippedObject','"/equipment"']:
  assert term not in s,(file,term)
print('Legacy equipment removal checks passed')
