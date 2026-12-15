from pathlib import Path
from typing import Annotated, Literal
from urllib.parse import quote

from argon2 import PasswordHasher
from fastapi import FastAPI, HTTPException, Depends, File, Form, Path as PathParam, Query, Response, UploadFile
from fastapi.security import HTTPBearer, HTTPAuthorizationCredentials
from pydantic import BaseModel, EmailStr, Field, FiniteFloat, StringConstraints, model_validator
import os
import jwt

from datetime import date, datetime, timedelta, timezone
from dotenv import load_dotenv


from api import medspase_core

app = FastAPI(title="MedSpase", version="0.1.0")
@app.get("/health", tags=["System"])
def health_check():
    return {
        "status": "ok",
        "service": "MedSpase API"
    }

bearer_scheme = HTTPBearer(auto_error=False)

DB_PATH = str(
    Path(__file__).resolve().parents[1]
    / "project"
    / "database"
    / "medspace.db"
)


password_hasher = PasswordHasher()

load_dotenv(Path(__file__).resolve().parents[1] / ".env")

DB_PATH = os.getenv("MEDSPASE_DB_PATH", DB_PATH)
JWT_SECRET = os.getenv("MEDSPASE_JWT_SECRET")

if not JWT_SECRET or len(JWT_SECRET) < 32:
    raise RuntimeError("JWT secret is not configured")


class RegisterRequest(BaseModel):
    first_name: str
    last_name: str
    email: EmailStr
    password: str = Field(min_length=8)
    confirm_password: str
    accept_terms: Literal[True]

class LoginRequest(BaseModel):
    email: EmailStr
    password: str


@app.post("/auth/register", status_code=201)
def register(request: RegisterRequest):

    if request.password != request.confirm_password:
        raise HTTPException(status_code=400, detail="Passwords do not match")

    first_name = request.first_name.strip()
    last_name = request.last_name.strip()
    email = str(request.email).lower()

    if not first_name or not last_name:
        raise HTTPException(status_code=400, detail="First name and last name are required")

    existing_user = medspase_core.get_user_by_email(DB_PATH, email)

    if existing_user is not None:
        raise HTTPException(status_code=409, detail="Email already registered")

    password_hash = password_hasher.hash(request.password)

    try:
        user_id = medspase_core.create_user(DB_PATH, first_name, last_name, email, password_hash)
    except Exception as exc:
        if "UNIQUE constraint failed" in str(exc):
            raise HTTPException(
                status_code=409,
                detail="Email already registered"
            ) from exc
        raise HTTPException(
            status_code=500,
            detail="Registration failed"
        ) from exc

    return {
        "id": user_id,
        "first_name": first_name,
        "last_name": last_name,
        "email": email
    }



from argon2.exceptions import VerifyMismatchError


def authenticate_user(email: str, password: str):
    user = medspase_core.get_user_by_email(DB_PATH, email)

    if user is None:
        return None

    try:
        password_hasher.verify(user["password_hash"],password)
    except VerifyMismatchError:
        return None

    return user


@app.post("/auth/login")
def login(request: LoginRequest):

    user = authenticate_user(str(request.email).lower(), request.password)

    if user is None:
        raise HTTPException(
            status_code=401,
            detail="Invalid email or password"
        )

    expires_at = (
        datetime.now(timezone.utc)
        + timedelta(minutes=45)
    )

    token = jwt.encode(
        {
            "sub": str(user["id"]),
            "exp": expires_at
        },
        JWT_SECRET,
        algorithm="HS256"
    )

    return {
        "access_token": token,
        "token_type": "bearer"
    }




def get_authenticated_user_id(
    credentials: HTTPAuthorizationCredentials | None = Depends(bearer_scheme)) -> int:

    if credentials is None:
        raise HTTPException(
            status_code=401,
            detail="Authentication required",
            headers={"WWW-Authenticate": "Bearer"}
        )

    try:
        payload = jwt.decode(
            credentials.credentials,
            JWT_SECRET,
            algorithms=["HS256"],
            options={"require": ["sub", "exp"]}
        )

        user_id = int(payload["sub"])

        if user_id <= 0:
            raise ValueError("Invalid user ID")

    except (jwt.InvalidTokenError, ValueError, TypeError):
        raise HTTPException(
            status_code=401,
            detail="Invalid or expired token",
            headers={"WWW-Authenticate": "Bearer"}
        )

    return user_id



@app.get("/auth/me")
def get_me(user_id: int = Depends(get_authenticated_user_id)):
    return {
        "id": user_id
    }


PatientId = Annotated[int, PathParam(gt=0, le=2**63 - 1)]
MeasurementTypeId = Annotated[int, PathParam(gt=0, le=2**63 - 1)]
AuthenticatedUserId = Annotated[int, Depends(get_authenticated_user_id)]


class PatientSummary(BaseModel):
    id: int
    name: str
    is_self: bool


class MeasurementTypeRequest(BaseModel):
    name: Annotated[str, StringConstraints(strip_whitespace=True, min_length=1)]
    unit: Annotated[str, StringConstraints(strip_whitespace=True, min_length=1)]


class MeasurementTypeResponse(MeasurementTypeRequest):
    id: int
    builtin_code: str | None
    requires_secondary: bool


class MeasurementValueRequest(BaseModel):
    value: FiniteFloat
    secondary_value: FiniteFloat | None = None


class MeasurementResponse(MeasurementValueRequest):
    date: date


def call_patient_core(action, *args):
    try:
        return action(DB_PATH, *args)
    except medspase_core.PatientResourceNotFound as exc:
        raise HTTPException(status_code=404, detail=str(exc)) from exc
    except medspase_core.AnalysisAlreadyCompleted as exc:
        raise HTTPException(status_code=409, detail=str(exc)) from exc
    except ValueError as exc:
        raise HTTPException(status_code=422, detail=str(exc)) from exc


@app.get("/patients", response_model=list[PatientSummary])
def list_patients(user_id: AuthenticatedUserId):
    return medspase_core.list_patients(DB_PATH, user_id)


@app.get("/patients/{patient_id}/measurement-types", response_model=list[MeasurementTypeResponse])
def list_measurement_types(patient_id: PatientId, user_id: AuthenticatedUserId):
    return call_patient_core(medspase_core.list_measurement_types, user_id, patient_id)


@app.post("/patients/{patient_id}/measurement-types", response_model=MeasurementTypeResponse,
          status_code=201)
def create_measurement_type(
    patient_id: PatientId, request: MeasurementTypeRequest, user_id: AuthenticatedUserId
):
    return call_patient_core(
        medspase_core.create_measurement_type, user_id, patient_id, request.name, request.unit
    )


@app.put("/patients/{patient_id}/measurements/{measurement_type_id}/{measurement_date}",
         response_model=MeasurementResponse)
def save_measurement(
    patient_id: PatientId, measurement_type_id: MeasurementTypeId, measurement_date: date,
    request: MeasurementValueRequest, user_id: AuthenticatedUserId
):
    call_patient_core(
        medspase_core.save_daily_measurement, user_id, patient_id, measurement_type_id,
        measurement_date.isoformat(), request.value, request.secondary_value
    )
    return MeasurementResponse(date=measurement_date, **request.model_dump())


@app.get("/patients/{patient_id}/measurements/{measurement_type_id}",
         response_model=list[MeasurementResponse])
def get_measurement_history(
    patient_id: PatientId, measurement_type_id: MeasurementTypeId, from_date: date, to_date: date,
    user_id: AuthenticatedUserId
):
    return call_patient_core(
        medspase_core.get_measurement_history, user_id, patient_id, measurement_type_id,
        from_date.isoformat(), to_date.isoformat()
    )



MedicationId = Annotated[int, PathParam(gt=0, le=2**63 - 1)]
MealRelation = Literal["fasting", "before_meal", "with_meal", "after_meal", "independent"]


class MedicationRequest(BaseModel):
    name: Annotated[str, StringConstraints(strip_whitespace=True, min_length=1)]
    intake_times: list[str] = Field(examples=[["10:00", "20:00"]])
    start_date: date | None = Field(default=None, description="Required for a course")
    end_date: date | None = Field(default=None, description="Leave empty for ongoing daily intake")
    meal_relation: MealRelation
    notes: str = ""

    @model_validator(mode="after")
    def require_course_start(self):
        if self.end_date is not None and self.start_date is None:
            raise ValueError("Start date is required for a course")
        return self


class MedicationResponse(MedicationRequest):
    id: int
    start_date: date


@app.get("/patients/{patient_id}/medications", response_model=list[MedicationResponse])
def list_medications(patient_id: PatientId, user_id: AuthenticatedUserId, on_date: date | None = None):
    """List all cards, or only those with intake times on the given date."""
    return call_patient_core(
        medspase_core.list_medications, user_id, patient_id, on_date.isoformat() if on_date else None
    )


def medication_core_fields(request: MedicationRequest, start_date: date | None):
    return (
        request.name,
        start_date.isoformat() if start_date else None,
        request.end_date.isoformat() if request.end_date else None,
        request.intake_times,
        getattr(medspase_core.MealRelation, request.meal_relation),
        request.notes,
    )


@app.post("/patients/{patient_id}/medications", response_model=MedicationResponse, status_code=201)
def create_medication(patient_id: PatientId, request: MedicationRequest, user_id: AuthenticatedUserId):
    return call_patient_core(
        medspase_core.create_medication, user_id, patient_id,
        *medication_core_fields(request, request.start_date or date.today())
    )


@app.get("/patients/{patient_id}/medications/{medication_id}", response_model=MedicationResponse)
def get_medication(patient_id: PatientId, medication_id: MedicationId, user_id: AuthenticatedUserId):
    return call_patient_core(medspase_core.get_medication, user_id, patient_id, medication_id)


@app.put("/patients/{patient_id}/medications/{medication_id}", response_model=MedicationResponse)
def update_medication(
    patient_id: PatientId, medication_id: MedicationId, request: MedicationRequest,
    user_id: AuthenticatedUserId
):
    return call_patient_core(
        medspase_core.update_medication, user_id, patient_id, medication_id,
        *medication_core_fields(request, request.start_date)
    )


@app.delete("/patients/{patient_id}/medications/{medication_id}", status_code=204, response_class=Response)
def delete_medication(patient_id: PatientId, medication_id: MedicationId, user_id: AuthenticatedUserId):
    call_patient_core(medspase_core.delete_medication, user_id, patient_id, medication_id)
    return Response(status_code=204)


AnalysisId = Annotated[int, PathParam(gt=0, le=2**63 - 1)]
AnalysisStatus = Literal["planned", "completed"]
MAX_ANALYSIS_PDF_SIZE = 10 * 1024 * 1024


class PlanAnalysisRequest(BaseModel):
    name: Annotated[str, StringConstraints(strip_whitespace=True, min_length=1)]
    due_date: date


class CompleteAnalysisRequest(BaseModel):
    completed_date: date | None = None


class AnalysisResponse(BaseModel):
    id: int
    name: str
    status: AnalysisStatus
    due_date: date | None
    completed_date: date | None
    result: str | None
    attachment_file_name: str | None


@app.get("/patients/{patient_id}/analyses", response_model=list[AnalysisResponse], tags=["Analyses"])
def list_analyses(patient_id: PatientId, status: AnalysisStatus, user_id: AuthenticatedUserId):
    return call_patient_core(
        medspase_core.list_analyses, user_id, patient_id, getattr(medspase_core.AnalysisStatus, status)
    )


@app.post("/patients/{patient_id}/analyses", response_model=AnalysisResponse, status_code=201, tags=["Analyses"])
def plan_analysis(patient_id: PatientId, request: PlanAnalysisRequest, user_id: AuthenticatedUserId):
    return call_patient_core(
        medspase_core.plan_analysis, user_id, patient_id, request.name, request.due_date.isoformat()
    )


@app.post("/patients/{patient_id}/analyses/{analysis_id}/complete",
          response_model=AnalysisResponse, tags=["Analyses"])
def complete_analysis(
    patient_id: PatientId, analysis_id: AnalysisId, user_id: AuthenticatedUserId,
    request: CompleteAnalysisRequest | None = None,
):
    completed_date = request.completed_date if request else None
    return call_patient_core(
        medspase_core.complete_analysis, user_id, patient_id, analysis_id,
        (completed_date or date.today()).isoformat(),
    )


@app.post("/patients/{patient_id}/analyses/{analysis_id}/attachment",
          response_model=AnalysisResponse, tags=["Analyses"])
def upload_analysis_pdf(
    patient_id: PatientId, analysis_id: AnalysisId, user_id: AuthenticatedUserId,
    file: Annotated[UploadFile, File(description="Result PDF, up to 10 MiB")],
    completed_date: Annotated[date | None, Form()] = None,
):
    file_name = file.filename
    if not file_name:
        raise HTTPException(status_code=422, detail="Analysis file name is required")

    content = file.file.read(MAX_ANALYSIS_PDF_SIZE + 1)
    if len(content) > MAX_ANALYSIS_PDF_SIZE:
        raise HTTPException(status_code=413, detail="Analysis PDF exceeds 10 MiB")

    return call_patient_core(
        medspase_core.attach_analysis_pdf, user_id, patient_id, analysis_id,
        (completed_date or date.today()).isoformat(), file_name, content,
    )


@app.get("/patients/{patient_id}/analyses/{analysis_id}/attachment",
         response_class=Response, tags=["Analyses"],
         responses={200: {"content": {"application/pdf": {"schema": {"type": "string", "format": "binary"}}}}})
def open_analysis_pdf(
    patient_id: PatientId, analysis_id: AnalysisId, user_id: AuthenticatedUserId,
    download: bool = True,
):
    """Download the original PDF. Use download=false to display it inline."""
    file_name, content = call_patient_core(
        medspase_core.get_analysis_attachment, user_id, patient_id, analysis_id
    )
    disposition = "attachment" if download else "inline"
    return Response(
        content=content,
        media_type="application/pdf",
        headers={
            "Content-Disposition": f"{disposition}; filename*=UTF-8''{quote(file_name, safe='')}",
            "Cache-Control": "no-store",
            "X-Content-Type-Options": "nosniff",
        },
    )


DoctorId = Annotated[int, PathParam(gt=0, le=2**63 - 1)]
VisitId = Annotated[int, PathParam(gt=0, le=2**63 - 1)]
RequiredVisitText = Annotated[str, StringConstraints(strip_whitespace=True, min_length=1)]
VisitDate = date


class DoctorRequest(BaseModel):
    full_name: RequiredVisitText
    specialty: str = ""
    workplace: str = ""
    contacts: str = ""
    is_favorite: bool = False

    def to_core(self):
        return medspase_core.DoctorCard(
            self.full_name, self.specialty, self.workplace, self.contacts, self.is_favorite
        )


class DoctorResponse(DoctorRequest):
    id: int


class VisitRequest(BaseModel):
    title: RequiredVisitText
    doctor_name: str = ""
    date: VisitDate | None = None
    note: str = ""

    def to_core(self):
        return medspase_core.VisitDetails(
            self.title, self.doctor_name, self.date.isoformat() if self.date else None, self.note
        )


class VisitResponse(VisitRequest):
    id: int
    status: Literal["planned", "completed"]


class CreatedRecord(BaseModel):
    id: int


@app.get("/patients/{patient_id}/doctors", response_model=list[DoctorResponse], tags=["Doctors"])
def list_doctors(patient_id: PatientId, user_id: AuthenticatedUserId, response: Response,
                 favorites_only: bool = False):
    response.headers["Cache-Control"] = "no-store"
    return call_patient_core(medspase_core.list_doctors, user_id, patient_id, favorites_only)


@app.post("/patients/{patient_id}/doctors", response_model=CreatedRecord, status_code=201, tags=["Doctors"])
def add_doctor(patient_id: PatientId, request: DoctorRequest, user_id: AuthenticatedUserId):
    return {"id": call_patient_core(medspase_core.add_doctor, user_id, patient_id, request.to_core())}


@app.put("/patients/{patient_id}/doctors/{doctor_id}", status_code=204, response_class=Response, tags=["Doctors"])
def update_doctor(patient_id: PatientId, doctor_id: DoctorId, request: DoctorRequest, user_id: AuthenticatedUserId):
    call_patient_core(medspase_core.update_doctor, user_id, patient_id, doctor_id, request.to_core())


@app.delete("/patients/{patient_id}/doctors/{doctor_id}", status_code=204, response_class=Response, tags=["Doctors"])
def delete_doctor(patient_id: PatientId, doctor_id: DoctorId, user_id: AuthenticatedUserId):
    call_patient_core(medspase_core.delete_doctor, user_id, patient_id, doctor_id)


@app.get("/patients/{patient_id}/visits", response_model=list[VisitResponse], tags=["Visits"])
def list_visits(patient_id: PatientId, user_id: AuthenticatedUserId, response: Response,
                on_date: Annotated[date | None, Query(description="Current calendar date in the user's time zone")] = None):
    response.headers["Cache-Control"] = "no-store"
    return call_patient_core(
        medspase_core.list_visits, user_id, patient_id, (on_date or date.today()).isoformat()
    )


@app.post("/patients/{patient_id}/visits", response_model=CreatedRecord, status_code=201, tags=["Visits"])
def plan_visit(patient_id: PatientId, request: VisitRequest, user_id: AuthenticatedUserId):
    return {"id": call_patient_core(medspase_core.plan_visit, user_id, patient_id, request.to_core())}


@app.put("/patients/{patient_id}/visits/{visit_id}", status_code=204, response_class=Response, tags=["Visits"])
def update_visit(patient_id: PatientId, visit_id: VisitId, request: VisitRequest, user_id: AuthenticatedUserId):
    call_patient_core(medspase_core.update_visit, user_id, patient_id, visit_id, request.to_core())


@app.delete("/patients/{patient_id}/visits/{visit_id}", status_code=204, response_class=Response, tags=["Visits"])
def delete_visit(patient_id: PatientId, visit_id: VisitId, user_id: AuthenticatedUserId):
    call_patient_core(medspase_core.delete_visit, user_id, patient_id, visit_id)
